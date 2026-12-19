// Offline checks for the bridge to the game's own tales (src/game/TalesBridge.h; docs/TALES-BRIDGE.md):
// quests.txt's tales words, the kinds' groups, the journal's own test, the census and its line,
// the moves between passes, the follow target, the follow guard and plan, and the adopt rule.
//   build\bin\tales_bridge_selftest.exe

#include <cstdio>
#include <string>
#include <unordered_map>
#include <vector>

#include "game/TalesBridge.h"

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
namespace tb = tsv::quests::tales;

tt::Place MakePlace(uint64_t id, const char* name, tt::Kind kind, tt::State state, int fort = 0) {
    tt::Place p;
    p.id = id;
    p.name = name;
    p.kind = kind;
    p.state = state;
    p.fort = fort;
    return p;
}

tb::Tale MakeTale(uint64_t id, int32_t kind, int32_t state, bool journal = false) {
    tb::Tale t;
    t.id = id;
    t.kind = kind;
    t.state = state;
    t.journal = journal;
    return t;
}

void TestWords() {
    Settings s = Parse("on", true);
    Check("words: on: tales on, tales_follow not", s.tales && !s.talesFollow && !s.unknown);
    s = Parse("on no_banner pin", true);
    Check("words: the shipped text keeps tales on", s.tales && !s.talesFollow && !s.unknown);
    Check("words: describe of the shipped text is unchanged", Describe(s) == "on: alert journal no_banner pin");
    s = Parse("on no_tales", true);
    Check("words: no_tales", s.on && !s.tales && !s.unknown && Describe(s) == "on: alert journal banner pin no_tales");
    s = Parse("on tales_follow", true);
    Check("words: tales_follow", s.tales && s.talesFollow && Describe(s) == "on: alert journal banner pin tales_follow");
    s = Parse("tales_follow no_tales_follow", true);
    Check("words: no_tales_follow", s.tales && !s.talesFollow);
    s = Parse("off tales tales_follow", true);
    Check("words: off drops both", !s.on && !s.tales && !s.talesFollow);
    s = Parse("", false);
    Check("words: no file: nothing", !s.tales && !s.talesFollow && !s.hideGameTales);
    s = Parse("on no_banner pin tales_follow", true);
    Check("words: the shipped text (2026-12-18): tales_follow and hide_game_tales",
          s.tales && s.talesFollow && s.hideGameTales && !s.unknown &&
              Describe(s) == "on: alert journal no_banner pin tales_follow");
    s = Parse("on show_game_tales", true);
    Check("words: show_game_tales", !s.hideGameTales && !s.unknown && Describe(s) == "on: alert journal banner pin show_game_tales");
    s = Parse("show_game_tales hide_game_tales", true);
    Check("words: hide_game_tales", s.hideGameTales && !s.unknown);
    s = Parse("off hide_game_tales", true);
    Check("words: off drops the hide", !s.hideGameTales);
}

void TestHide() {
    Check("hide: off hides nothing", !tb::HideFromJournal(false, 8) && !tb::HideFromJournal(false, 0));
    Check("hide: main, side, mythic and memory tales", tb::HideFromJournal(true, 0) && tb::HideFromJournal(true, 3) &&
                                                          tb::HideFromJournal(true, 8) && tb::HideFromJournal(true, 15) &&
                                                          tb::HideFromJournal(true, 19) && tb::HideFromJournal(true, 33));
    Check("hide: the camps (our tales) stay", !tb::HideFromJournal(true, 20) && !tb::HideFromJournal(true, 21) &&
                                                 !tb::HideFromJournal(true, 22));
    Check("hide: activities and Legends stay", !tb::HideFromJournal(true, 16) && !tb::HideFromJournal(true, 17) &&
                                                  !tb::HideFromJournal(true, 18) && !tb::HideFromJournal(true, 23) &&
                                                  !tb::HideFromJournal(true, 32) && !tb::HideFromJournal(true, -1));
}

void TestGroups() {
    Check("groups: Gold is main", tb::GroupOf(0) == tb::Group::Main && tb::GroupOf(7) == tb::Group::Main);
    Check("groups: Silver is side", tb::GroupOf(8) == tb::Group::Side && tb::GroupOf(15) == tb::Group::Side);
    Check("groups: HutBuilder and Bronze are other", tb::GroupOf(16) == tb::Group::Other && tb::GroupOf(17) == tb::Group::Other);
    Check("groups: Legends", tb::GroupOf(18) == tb::Group::Legends);
    Check("groups: LegendaryItem is mythic", tb::GroupOf(19) == tb::Group::Mythic);
    Check("groups: the camps", tb::GroupOf(20) == tb::Group::Camp && tb::GroupOf(21) == tb::Group::Camp &&
                                   tb::GroupOf(22) == tb::Group::Camp);
    Check("groups: Ambient is other", tb::GroupOf(23) == tb::Group::Other);
    Check("groups: Memory is main", tb::GroupOf(33) == tb::Group::Main);
    Check("groups: out of range is other", tb::GroupOf(-1) == tb::Group::Other && tb::GroupOf(99) == tb::Group::Other);
    Check("groups: tales", tb::IsTale(0) && tb::IsTale(8) && tb::IsTale(19) && tb::IsTale(21) && !tb::IsTale(23) &&
                               !tb::IsTale(18) && !tb::IsTale(-1));
    Check("groups: names", std::string(tb::GroupName(tb::Group::Side)) == "side" &&
                               std::string(tb::GroupName(tb::Group::Camp)) == "camp");
    Check("states: names", std::string(tb::StateName(2)) == "Available" && std::string(tb::StateName(4)) == "Complete" &&
                               std::string(tb::StateName(9)) == "?");
}

void TestJournal() {
    Check("journal: hidden by its flag", !tb::InJournal(8, 8, 3, 1, 0x18));
    Check("journal: a mythic tale always", tb::InJournal(0, 19, 0, 0, 0));
    Check("journal: unavailable never", !tb::InJournal(0, 8, 0, 1, 0x18));
    Check("journal: known byte", tb::InJournal(0, 8, 2, 1, 0));
    Check("journal: flags 0x10", tb::InJournal(0, 8, 2, 0, 0x10));
    Check("journal: flags 0x08", tb::InJournal(0, 8, 4, 0, 0x08));
    Check("journal: nothing known", !tb::InJournal(0, 8, 2, 0, 0x04));
}

void TestCensus() {
    std::vector<tb::Tale> all = {MakeTale(1, 8, 2, true), MakeTale(2, 8, 3, true), MakeTale(3, 0, 4), MakeTale(4, 21, 2, true),
                                 MakeTale(5, 23, 3), MakeTale(6, 19, 0, true)};
    const tb::Census c = tb::CensusOf(all);
    Check("census: counts", c.missions == 6 && c.n[1][2] == 1 && c.n[1][3] == 1 && c.n[0][4] == 1 && c.n[4][2] == 1 &&
                                c.n[5][3] == 1 && c.journal[1] == 2 && c.journal[4] == 1 && c.journal[2] == 1);
    const std::string line = tb::CensusText(c);
    Check("census: the line", line.find("side 1 available, 1 active, 0 done, 2 in the journal") != std::string::npos &&
                                  line.find("main 0 available, 0 active, 1 done") != std::string::npos &&
                                  line.find("camp 1 available") != std::string::npos &&
                                  line.find("(6 missions read)") != std::string::npos &&
                                  line.find("other") == std::string::npos);
    tb::Census d = c;
    Check("census: equal", d == c && !(d != c));
    d.n[1][2] = 5;
    Check("census: differs", d != c);
}

void TestMoves() {
    std::unordered_map<uint64_t, int32_t> before;
    std::vector<tb::Tale> pass = {MakeTale(1, 8, 2), MakeTale(2, 23, 2), MakeTale(3, 21, 2), MakeTale(0, 8, 2)};
    size_t total = 99;
    Check("moves: the first pass moves nothing", tb::MovesOf(&before, pass, 8, &total).empty() && total == 0 &&
                                                     before.size() == 3);
    pass[0].state = 3;  // a side tale started
    pass[1].state = 4;  // an ambient mission: not a tale
    pass[2].state = 4;  // a camp freed
    std::vector<tb::Move> m = tb::MovesOf(&before, pass, 8, &total);
    Check("moves: the tales' moves only", m.size() == 2 && total == 2 && m[0].tale.id == 1 && m[0].from == 2 &&
                                             m[0].tale.state == 3 && m[1].tale.id == 3 && m[1].from == 2);
    Check("moves: the states kept", before[1] == 3 && before[2] == 4 && before[3] == 4);
    Check("moves: nothing new", tb::MovesOf(&before, pass, 8, &total).empty() && total == 0);
    pass[0].state = 4;
    pass[2].state = 2;
    m = tb::MovesOf(&before, pass, 1, &total);
    Check("moves: at most `most`, the total counted", m.size() == 1 && total == 2);
    pass.push_back(MakeTale(9, 8, 3));
    m = tb::MovesOf(&before, pass, 8, &total);
    Check("moves: a tale first seen later is not a move", m.empty() && before[9] == 3);
}

Book MakeBook(uint64_t camp, uint64_t village) {
    Book b;
    std::vector<tt::Place> places = {MakePlace(camp, "Farmstead", tt::Kind::Camp, tt::State::Occupied, 2),
                                     MakePlace(village, "Komatsu", tt::Kind::Village, tt::State::Raided)};
    b.Rebuild(places, 1000);
    return b;
}

void TestFollowTarget() {
    const uint64_t camp = 0xA38F29B77A707A1Eull, village = 0x1234;
    const Book book = MakeBook(camp, village);
    uint64_t fortId = 0, raidId = 0;
    for (const Quest& q : book.All()) {
        if (q.kind == Kind::Fortress && q.key == camp) fortId = Book::Id(q);
        if (q.kind == Kind::Raid && q.key == village) raidId = Book::Id(q);
    }
    Check("target: the book has the fortress quest", fortId != 0);
    const Settings follow = Parse("on tales_follow", true), plain = Parse("on", true), noTales = Parse("on no_tales tales_follow", true);
    Check("target: a picked fortress tale", tb::FollowTarget(follow, book, fortId) == camp);
    Check("target: only with tales_follow", tb::FollowTarget(plain, book, fortId) == 0);
    Check("target: no_tales wins", tb::FollowTarget(noTales, book, fortId) == 0);
    Check("target: nothing picked", tb::FollowTarget(follow, book, 0) == 0);
    Check("target: a raid is never followed", raidId == 0 || tb::FollowTarget(follow, book, raidId) == 0);
    Check("target: an unknown pick", tb::FollowTarget(follow, book, 0x77) == 0);
}

void TestGuard() {
    using G = tb::FollowGuard;
    Check("guard: ok", tb::GuardFollow(true, true, 0, true, 21, 2, true) == G::Ok);
    Check("guard: active ok", tb::GuardFollow(true, true, 0, true, 20, 3, true) == G::Ok);
    Check("guard: not found", tb::GuardFollow(false, true, 0, true, 21, 2, true) == G::NotFound);
    Check("guard: not at its slot", tb::GuardFollow(true, false, 0, true, 21, 2, true) == G::NotNode);
    Check("guard: not a mission", tb::GuardFollow(true, true, 1, true, 21, 2, true) == G::NotMission);
    Check("guard: not pointing back", tb::GuardFollow(true, true, 0, false, 21, 2, true) == G::NotBack);
    Check("guard: a side tale is not ours to follow", tb::GuardFollow(true, true, 0, true, 8, 2, true) == G::NotCamp);
    Check("guard: complete", tb::GuardFollow(true, true, 0, true, 22, 4, true) == G::NotOpen);
    Check("guard: unavailable", tb::GuardFollow(true, true, 0, true, 22, 0, true) == G::NotOpen);
    Check("guard: the game says no", tb::GuardFollow(true, true, 0, true, 22, 2, false) == G::GameSaysNo);
    Check("guard: names", std::string(tb::FollowGuardName(G::NotOpen)) == "not Available or Active");
}

void TestPlan() {
    using S = tb::FollowStep;
    tb::FollowIn in;
    Check("plan: nothing at all", tb::PlanFollow(in) == S::Nothing);
    in.want = 5;
    Check("plan: nothing followed: follow", tb::PlanFollow(in) == S::Follow);
    in.followed = 5;
    Check("plan: the pick followed already: adopted", tb::PlanFollow(in) == S::Adopt);
    in.ours = 5;
    Check("plan: ours followed: nothing", tb::PlanFollow(in) == S::Nothing);
    in.ours = 0;
    in.followed = 7;
    Check("plan: the player's own tale is left", tb::PlanFollow(in) == S::Nothing);
    in.newPick = true;
    Check("plan: a new pick takes over", tb::PlanFollow(in) == S::Follow);
    in = tb::FollowIn{};
    in.want = 5;
    in.ours = 3;
    in.followed = 3;
    Check("plan: ours moves to the new pick", tb::PlanFollow(in) == S::Follow);
    in.want = 0;
    Check("plan: no pick: ours let go", tb::PlanFollow(in) == S::Release);
    in.followed = 7;
    Check("plan: ours taken by the player: lost, never forced", tb::PlanFollow(in) == S::Lost);
    in.followed = 0;
    Check("plan: ours ended: lost", tb::PlanFollow(in) == S::Lost);
    in = tb::FollowIn{};
    in.want = 5;
    in.refused = true;
    Check("plan: refused: waits", tb::PlanFollow(in) == S::Nothing);
    in.newPick = true;
    Check("plan: refused, a new pick: tries", tb::PlanFollow(in) == S::Follow);
    Check("plan: names", std::string(tb::FollowStepName(S::Release)) == "let go" &&
                             std::string(tb::FollowStepName(S::Adopt)) == "adopt");
}

void TestAdopt() {
    const uint64_t camp = 0xA38F29B77A707A1Eull, village = 0x1234;
    const Book book = MakeBook(camp, village);
    uint64_t fortId = 0;
    for (const Quest& q : book.All()) {
        if (q.kind == Kind::Fortress && q.key == camp) fortId = Book::Id(q);
    }
    Check("adopt: the game's track of our camp", tb::AdoptPick(camp, 0, 0, false, book, 0) == fortId);
    Check("adopt: not the load's own reading", tb::AdoptPick(camp, 0, 0, true, book, 0) == 0);
    Check("adopt: not ours", tb::AdoptPick(camp, 0, camp, false, book, 0) == 0);
    Check("adopt: not already picked", tb::AdoptPick(camp, 0, 0, false, book, fortId) == 0);
    Check("adopt: not unchanged", tb::AdoptPick(camp, camp, 0, false, book, 0) == 0);
    Check("adopt: a side tale is not ours", tb::AdoptPick(0x5555, 0, 0, false, book, 0) == 0);
    Check("adopt: none followed", tb::AdoptPick(0, camp, 0, false, book, 0) == 0);
    Check("adopt: a raid's village is not a fortress", tb::AdoptPick(village, 0, 0, false, book, 0) == 0);
}

void TestPlaceMap() {
    using P = tb::PlaceTale;
    tb::PlaceRead r;
    Check("place: not in this world", tb::MapPlace(r) == P::NoPlace && tb::TaleNodeOf(r) == 0);
    r.found = true;
    r.placeKind = 0;  // a Town with no occupation missions (live 2026-12-18: 0x26691D0AC6151C5F)
    Check("place: a town with no liberation mission", tb::MapPlace(r) == P::NoMission && tb::TaleNodeOf(r) == 0);
    r.hasOcc = true;
    Check("place: its mission unread", tb::MapPlace(r) == P::Unread && tb::TaleNodeOf(r) == 0);
    r.occRead = true;
    r.occId = 0xD940CAA826BCB89Dull;  // m_gp_rescue_shimura, a castle's
    r.occKind = 0;
    r.occState = 4;
    Check("place: a story mission is never followed", tb::MapPlace(r) == P::Story && tb::TaleNodeOf(r) == 0);
    r.occId = 0x1234;
    r.occKind = 23;  // Ambient
    Check("place: not a camp's kind", tb::MapPlace(r) == P::NotCamp && tb::TaleNodeOf(r) == 0);
    r.occKind = 21;  // Farmstead
    r.placeKind = 3;
    Check("place: a camp's tale", tb::MapPlace(r) == P::Camp && tb::TaleNodeOf(r) == 0x1234);
    r.occKind = 8;  // Silver: a side tale's node in a place's slot is not ours
    Check("place: a side tale is not ours", tb::MapPlace(r) == P::NotCamp);
    Check("place: texts", std::string(tb::PlaceTaleText(P::NoMission)).find("no liberation mission") == 0 &&
                              std::string(tb::PlaceTaleText(P::Camp)).find("followable") != std::string::npos);
}

void TestNames() {
    tb::Tale t = MakeTale(0x10, 8, 2);
    Check("names: with a title", tb::TaleName(t, "The Heart") == "Silver \"The Heart\" (0x0000000000000010)");
    Check("names: without", tb::TaleName(t, "") == "Silver (0x0000000000000010)");
}

}  // namespace

int main() {
    TestWords();
    TestGroups();
    TestHide();
    TestJournal();
    TestCensus();
    TestMoves();
    TestFollowTarget();
    TestGuard();
    TestPlan();
    TestAdopt();
    TestPlaceMap();
    TestNames();
    std::printf("tales_bridge_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
