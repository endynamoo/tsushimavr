// Offline checks for the macro loop's two probes (docs/MACRO-PROBES.md): the one-shot ask
// (src/game/ProbeAsk.h), the craft bank's kinds, plan, verdicts, owed record and fallback ledger
// (src/game/CraftBank.h), and the follower probe's donors, order and verdicts (src/game/FollowerProbe.h).
//   build\bin\craft_bank_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "game/CraftBank.h"
#include "game/FollowerProbe.h"
#include "game/GroupWatch.h"
#include "game/ProbeAsk.h"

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

void TestAsk() {
    using namespace tsv::probeask;
    Check("words: comments, case, gaps", Words("On ; Probe # probe_undo\r\n# all\n  rate 2\n") == "on probe rate 2");
    Check("has: whole words only", Has("on probe", "probe") && !Has("probe_undo", "probe") && Has("probe_undo", "probe_undo") &&
                                       !Has("# probe", "probe") && !Has("", "probe") && !Has("x", ""));
    using Said = Latch::Said;
    Latch l;
    Check("latch: there at the start is no ask", l.See(true) == Said::StaleAtStart);
    Check("latch: saved again with it still there is no ask", l.See(true) == Said::Nothing);
    Check("latch: taken out", l.See(false) == Said::TakenOut);
    Check("latch: put back asks", l.See(true) == Said::Asked);
    Check("latch: once", l.See(true) == Said::Nothing && l.See(true) == Said::Nothing);
    Latch m;
    Check("latch: no file, then the word", m.See(false) == Said::Nothing && m.See(true) == Said::Asked);
}

void TestCraft() {
    using namespace tsv::craftbank;
    Check("kinds: materials and money only", !BankKind(-1) && !BankKind(0) && !BankKind(18) && BankKind(19) && BankKind(kSteel) &&
                                                 BankKind(kSupplies) && BankKind(44) && !BankKind(45) && !BankKind(46) &&
                                                 BankKind(47) && !BankKind(48));
    Check("kinds: the names are the game's", std::strcmp(tsv::gameinv::CraftName(kSupplies), "Supplies") == 0 &&
                                                 std::strcmp(tsv::gameinv::CraftName(kSteel), "Steel") == 0);
    const Reading r{93, 99999, 0};
    Check("plan: fits", Plan(kSupplies, 10, r, false) == Why::Ok && Plan(kSupplies, -10, r, false) == Why::Ok);
    Check("plan: the limits", Plan(15, 10, r, true) == Why::NotKind && Plan(kSupplies, 0, r, true) == Why::NoChange &&
                                  Plan(kSupplies, 10000, r, true) == Why::TooMuch && Plan(kSupplies, -94, r, true) == Why::NotEnough &&
                                  Plan(kSupplies, -93, r, true) == Why::Ok);
    // The game cuts a count down to the most when it adds: never asked.
    Check("plan: over the most", Plan(kSupplies, 10, {93, 100, 0}, true) == Why::OverMost &&
                                     Plan(kSupplies, 7, {93, 100, 0}, true) == Why::Ok);
    Check("plan: a most of 0 would empty it", Plan(kSupplies, 10, {93, 0, 0}, true) == Why::OverMost);
    Check("plan: unread is never asked", Plan(kSupplies, 10, {-1, 100, 0}, true) == Why::NotRead &&
                                             Plan(kSupplies, 1, {5, -1, 0}, true) == Why::NotRead &&
                                             Plan(kSupplies, 1, {5, 100, -1}, true) == Why::NotRead);
    Check("plan: the first of a kind only for the economy", Plan(kSteel, 10, {0, 100, 0}, false) == Why::NoneYet &&
                                                                Plan(kSteel, 10, {0, 100, 0}, true) == Why::Ok);
    Check("plan: the horse's share", Plan(kSteel, 1, {5, 100, 3}, true) == Why::HorseShare);
    Check("fits", Fits(10, {93, 100, 0}) == 7 && Fits(10, {120, 100, 0}) == 0 && Fits(5, {93, 100, 0}) == 5 &&
                      Fits(-5, {3, 100, 0}) == -3 && Fits(10, {-1, 100, 0}) == 0);

    Check("verify", Verify(93, 10, 103) == Outcome::Took && Verify(103, -10, 93) == Outcome::Took &&
                        Verify(93, 10, 93) == Outcome::Refused && Verify(93, 10, 97) == Outcome::Partial &&
                        Verify(93, -10, 90) == Outcome::Partial && Verify(93, 10, 0) == Outcome::Wrong &&
                        Verify(93, 10, 120) == Outcome::Wrong && Verify(93, 10, -1) == Outcome::Wrong);

    Reading all[kKinds];
    for (Reading& x : all) x = {0, 99, 0};
    Check("second: none the player has", SecondKind(all) == -1);
    all[19] = {4, 99, 0};
    Check("second: bamboo in steel's place", SecondKind(all) == 19);
    all[22] = {95, 99, 0};
    Check("second: ore would not fit", SecondKind(all) == 19);
    all[kSteel] = {2, 99, 0};
    Check("second: steel first", SecondKind(all) == kSteel);

    const Owed o{kSupplies, 10, 93};
    Check("judge", Judge(o, 103) == Found::Exact && Judge(o, 93) == Found::NotThere && Judge(o, 110) == Found::Gained &&
                       Judge(o, 98) == Found::Unclear && Judge(o, 50) == Found::Unclear);
    Check("take back: exactly what was added", TakeBack(o, 103, false) == 10 && TakeBack(o, 110, false) == 10);
    Check("take back: never from a save without it", TakeBack(o, 93, false) == 0 && TakeBack(o, 93, true) == 0);
    Check("take back: unclear only when asked", TakeBack(o, 98, false) == 0 && TakeBack(o, 98, true) == 10);
    Check("take back: never under 0", TakeBack(o, 5, true) == 0);

    const std::vector<Owed> two = {{kSupplies, 10, 93}, {kSteel, 4, 2}};
    const std::vector<Owed> back = ParseOwed(OwedText(two));
    Check("owed: reads back", back.size() == 2 && back[0].kind == kSupplies && back[0].added == 10 && back[0].before == 93 &&
                                  back[1].kind == kSteel && back[1].added == 4 && back[1].before == 2);
    Check("owed: nonsense is nothing", ParseOwed("").empty() && ParseOwed("owed 42 10 93\n").empty() &&
                                           ParseOwed("craft_probe 1\nowed 3 10 1\nowed 42 -5 1\nowed 42\n").empty());

    Ledger l;
    Check("ledger: add and take", l.Add(kSteel, 5) && l.Add(kSteel, -2) && l.have[kSteel] == 3);
    Check("ledger: refusals change nothing", !l.Add(kSteel, -4) && !l.Add(3, 1) && !l.Add(-1, 1) && !l.Add(kSteel, 10000) &&
                                                 l.have[kSteel] == 3);
    Ledger m;
    Check("ledger: unknown lines kept", ParseLedger("economy 1\r\nitem 31 3\r\nfuture 7 x\r\nitem 99 1\r\n", &m) &&
                                            m.have[kSteel] == 3 && m.other.size() == 2 && m.other[0] == "future 7 x");
    Ledger n;
    Check("ledger: reads back the same", ParseLedger(LedgerText(m), &n) && LedgerText(n) == LedgerText(m) && n.have[kSteel] == 3);
    Check("ledger: not one", !ParseLedger("", &n) && !ParseLedger("item 31 3\n", &n) && n.have[kSteel] == 0);
}

namespace fp = tsv::followerprobe;

fp::Donor Friend(int32_t archetype, float m) {
    fp::Donor d;
    d.alive = d.maySpawn = d.sideKnown = true;
    d.archetype = archetype;
    d.towards = 1;
    d.meters = m;
    return d;
}

void TestDonors() {
    using namespace fp;
    constexpr int32_t kSamurai = 13, kPed = 14, kDog = 4;
    Check("donor: friendly", JudgeDonor(Friend(kSamurai, 20)) == Verdict::Good && JudgeDonor(Friend(kPed, 20)) == Verdict::Good);
    Donor d = Friend(kSamurai, 20);
    d.towards = 2;
    Check("donor: hostile by the game's answer", JudgeDonor(d) == Verdict::Hostile);
    d = Friend(kSamurai, 20);
    d.enemySide = true;  // allied by a field, the enemies' by the side test: bout 384's clones
    Check("donor: the enemies' side", JudgeDonor(d) == Verdict::Hostile);
    d = Friend(kSamurai, 20);
    d.ours = true;
    Check("donor: one the mod turned is no evidence", JudgeDonor(d) == Verdict::Ours);
    d = Friend(kSamurai, 20);
    d.towards = -1;
    d.sideKnown = false;
    Check("donor: no side read", JudgeDonor(d) == Verdict::NoSide);
    d = Friend(kSamurai, 20);
    d.maySpawn = false;
    Check("donor: may not spawn", JudgeDonor(d) == Verdict::MayNot);
    Check("donor: an animal, too far, dead", JudgeDonor(Friend(kDog, 5)) == Verdict::Animal &&
                                                 JudgeDonor(Friend(kSamurai, 101)) == Verdict::TooFar &&
                                                 JudgeDonor(Donor{}) == Verdict::Dead);
    const Donor list[] = {Friend(kPed, 5), Friend(kSamurai, 60), Friend(kSamurai, 40), Friend(kSamurai, 300)};
    Check("pick: a fighter first, the nearest", PickDonor(list, 4) == 2);
    Check("pick: a villager if no fighter", PickDonor(list, 1) == 0 && PickDonor(list, 0) == -1);
}

void TestFile() {
    using namespace fp;
    const Config c = Parse("probe\n");
    Check("file: every group in order", c.probe && NextSeed(c, -1) == 0 && NextSeed(c, 0) == 1 && NextSeed(c, 1) == 2 &&
                                            NextSeed(c, 2) == -1);
    const Config r = Parse("Probe ronin # japanese");
    Check("file: one group", r.probe && NextSeed(r, -1) == 2 && NextSeed(r, 2) == -1);
    Check("file: none", NextSeed(Parse("probe noseed ronin"), -1) == -1 && !Parse("").probe && !Parse("# probe").probe);
}

void TestPlaces() {
    using namespace fp;
    const float me[3] = {0, 0, 0}, x[3] = {100, 0, 0}, y[3] = {0, 100, 0}, back[3] = {-100, 1, 0};
    Check("way: ahead, left, right, behind", std::strcmp(WayText(me, 0, x), "ahead") == 0 &&
                                                 std::strcmp(WayText(me, 0, y), "to your left") == 0 &&
                                                 std::strcmp(WayText(me, 3.14159f, y), "to your right") == 0 &&
                                                 std::strcmp(WayText(me, 0, back), "behind you") == 0);
    float spot[3], face = 0;
    StandSpot(me, 0.0f, spot, &face);
    Check("stand: ahead, facing you", std::fabs(spot[0] - kStandAheadCm) < 0.01f && std::fabs(spot[1]) < 0.01f &&
                                          std::fabs(std::fabs(face) - 3.14159265f) < 0.001f);
    Check("wrap", std::fabs(Wrap(7.0f) - (7.0f - 6.2831853f)) < 1e-4f && std::fabs(Wrap(-4.0f) - (6.2831853f - 4.0f)) < 1e-4f);
}

void TestVerdicts() {
    using namespace fp;
    Stand s;
    Check("stood: no look is lost", JudgeStand(s) == Stood::Lost);
    for (int i = 0; i < 100; ++i) s.Look(20, 5);
    Check("stood: held", JudgeStand(s) == Stood::Held);
    s.turns = 2;
    Check("stood: held with a turn", JudgeStand(s) == Stood::HeldTurned);
    s.turns = kMostTurns + 1;
    Check("stood: turns away", JudgeStand(s) == Stood::TurnsAway);
    s.attacks = 1;
    Check("stood: fought", JudgeStand(s) == Stood::Fought);
    s.lost = true;
    Check("stood: lost", JudgeStand(s) == Stood::Lost);
    Stand w;
    for (int i = 0; i < 100; ++i) w.Look(i < 11 ? 300.0f : 10.0f, 0);
    Check("stood: walks off", JudgeStand(w) == Stood::WalksOff && w.mostOffCm == 300.0f);

    Fight f;
    Check("fight: no enemy", std::strncmp(FightText(f), "NOT SETTLED", 11) == 0);
    f.enemiesNear = true;
    Check("fight: none", std::strncmp(FightText(f), "NO hit", 6) == 0 && !FightSettled(f));
    f.onEnemies = 1;
    Check("fight: half", std::strncmp(FightText(f), "HALF", 4) == 0);
    f.byEnemies = 1;
    Check("fight: both", std::strncmp(FightText(f), "YES", 3) == 0 && FightSettled(f));
    f.onPlayer = 1;
    Check("fight: on the player", std::strncmp(FightText(f), "NO: they", 8) == 0);
}

fp::Donor Foe(int32_t archetype, float m) {
    fp::Donor d = Friend(archetype, m);
    d.towards = 2;
    d.enemySide = true;
    return d;
}

// An enemy fighter to turn, when nobody friendly comes.
void TestTurned() {
    using namespace fp;
    constexpr int32_t kSkirmisher = 0, kSpearman = 2, kDog = 4, kPed = 14, kWarlord = 33, kRonin = 46, kBandit = 47, kOni = 53;
    Check("turned: the names", std::strcmp(tsv::animal::Name(kRonin), "Ronin") == 0 && std::strcmp(tsv::animal::Name(kBandit), "BanditSkirmisher") == 0 &&
                                   std::strcmp(tsv::animal::Name(kWarlord), "WarlordShieldman") == 0 && std::strcmp(tsv::animal::Name(kOni), "Crowmaster") == 0);
    Check("turned: a bandit or a ronin before a Mongol", TurnRank(Foe(kBandit, 40)) == 0 && TurnRank(Foe(kRonin, 40)) == 0 && TurnRank(Foe(kSkirmisher, 40)) == 1);
    Check("turned: never a leader, an Oni, an animal, a villager", TurnRank(Foe(kWarlord, 40)) < 0 && TurnRank(Foe(kOni, 40)) < 0 &&
                                                                       TurnRank(Foe(kDog, 40)) < 0 && TurnRank(Foe(kPed, 40)) < 0);
    Check("turned: never a friend", TurnRank(Friend(kBandit, 40)) < 0);
    Check("turned: never from beside the player, nor far off", TurnRank(Foe(kBandit, 14)) < 0 && TurnRank(Foe(kBandit, 151)) < 0);
    Donor dead = Foe(kBandit, 40), ours = dead, not_now = dead;
    dead.alive = false;
    ours.ours = true;
    not_now.maySpawn = false;
    Check("turned: alive, not the mod's, spawnable", TurnRank(dead) < 0 && TurnRank(ours) < 0 && TurnRank(not_now) < 0);
    const Donor list[] = {Foe(kSkirmisher, 20), Foe(kBandit, 90), Foe(kBandit, 60), Foe(kSpearman, 16), Friend(kBandit, 20)};
    Check("turned: the best kind, then the nearest", PickTurned(list, 5) == 2 && PickTurned(list, 1) == 0 && PickTurned(list, 0) == -1);

    // The word: at once, no group asked for.
    Check("turned: the word", Parse("probe turned").turned && !Parse("probe").turned);
    Run r;
    r.Start(Parse("probe turned"), 10);
    In in;
    in.now = 10;
    Check("turned: nobody near yet", r.Step(in) == Do::None);
    in.friendNear = true;
    Check("turned: the word passes a friend over", r.Step(in) == Do::None);
    in.turnNear = true;
    Check("turned: a copy", r.Step(in) == Do::Copy && r.turned() && r.phase() == Phase::Waiting);
    // Without it: only when every friendly group was tried.
    Run l;
    l.Start(Parse("probe japanese"), 10);
    In q;
    q.now = 10;
    q.turnNear = true;
    Check("turned: a friendly group first", l.Step(q) == Do::AskGroup && !l.turned());
    q.groupStuck = true;
    q.now = 20;
    Check("turned: then the last resort", l.Step(q) == Do::Copy && l.turned());
    l.CopyRefused(q.now);
    Check("turned: refused: again the same kind", l.Step(q) == Do::Copy && l.turned());
    Run t;
    t.Start(Parse("probe turned"), 10);
    In late;
    late.now = 10 + kLookMostMs + 1;
    Check("turned: no enemy near in time", t.Step(late) == Do::Finish);
}

// What became of a group asked for: every way it can come to nobody has its own words.
void TestWatch() {
    using namespace tsv::groupwatch;
    using Made = Watch::Made;
    const float at[3] = {1000, 2000, 30}, near_[3] = {1300, 2000, 90}, far_[3] = {9000, 2000, 30};
    Watch w;
    Check("watch: nothing watched", !w.On() && !w.Begins(at, 5) && !w.Start(1, 2, 3, true));
    w.Expect(1, at, 100);
    Check("watch: waits for the spawn", w.On() && w.made() == Made::Waiting && w.Begins(near_, 200) && !w.Begins(far_, 200) && !w.Begins(at, 100 + Watch::kSpawnMs + 1));
    Check("watch: why: never spawned", std::strstr(WhyNobody(w.made(), w.Total()), "never spawned"));
    Check("watch: a roster of another group", !w.Start(7, 70, 3, false));
    Check("watch: started inside the spawn", w.Start(10, 0, 3, true));
    w.Over(500, 55);
    Check("watch: made; later rosters by the instance", w.made() == Made::Yes && w.Start(11, 55, 2, false) && !w.Start(12, 56, 2, false) && !w.Start(13, 0, 2, false));
    w.Answer(10, 0xAA, Said::Game);
    w.Answer(10, 0xBB, Said::Game);
    w.Answer(10, 0xCC, Said::Yes);
    w.Answer(11, 0xDD, Said::Overrun);
    w.Answer(99, 0xDD, Said::Yes);
    Sum s = w.Total();
    Check("watch: the answers counted", s.rosters == 2 && s.wanted == 5 && s.byGame == 2 && s.yes == 1 && s.byOverrun == 1 && s.notAsked == 1 && w[0].gameNo == 0xAA);
    Check("watch: why: made, no person", std::strstr(WhyNobody(w.made(), s), "none has a person"));
    w[0].members = w[0].persons = 1;
    Check("watch: why: dead", std::strstr(WhyNobody(w.made(), w.Total()), "dead"));
    w[0].alive = 1;
    Check("watch: somebody lives", std::strstr(WhyNobody(w.made(), w.Total()), "IS alive"));
    w[0].alive = 0;
    w.Ended(10);
    w.Ended(11);
    w.Answer(10, 1, Said::Yes);
    s = w.Total();
    Check("watch: why: ended", s.ended == 2 && s.yes == 1 && s.persons == 0 && std::strstr(WhyNobody(w.made(), s), "ended"));
    Check("watch: one line", SumText(w.made(), s).find("2 refused by the game's spawn manager, 1 by overrun") != std::string::npos);

    Sum n;
    Check("watch: why: no roster, wants nobody", std::strstr(WhyNobody(Made::Yes, n), "no roster") && (n.rosters = 1, std::strstr(WhyNobody(Made::Yes, n), "want nobody")));
    n.wanted = 3;
    Check("watch: why: never asked", std::strstr(WhyNobody(Made::Yes, n), "never asked"));
    n.byGame = 3;
    Check("watch: why: the game", std::strstr(WhyNobody(Made::Yes, n), "the game's own"));
    n.byGame = 0, n.byOverrun = 3;
    Check("watch: why: overrun", std::strstr(WhyNobody(Made::Yes, n), "overrun"));
    n.byOverrun = 0, n.byOni = 3;
    Check("watch: why: the Oni rules", std::strstr(WhyNobody(Made::Yes, n), "Oni"));
    Watch e;
    e.Expect(0, at, 1);
    e.Over(0, 0);
    Check("watch: why: the spawn made nothing", std::strstr(WhyNobody(e.made(), e.Total()), "made nothing"));
    Watch m;
    m.Expect(0, at, 1);
    for (uintptr_t i = 1; i <= Watch::kMost + 3; ++i) m.Start(i, 0, 1, true);
    Check("watch: more rosters than kept", m.count() == Watch::kMost && m.over() == 3);
}

void TestRun() {
    using namespace fp;
    // The whole way: a group asked for, met, a copy, the check, the minute, beside, hits both ways.
    Run r;
    Check("run: off does nothing", r.Step(In{}) == Do::None);
    r.Start(Parse("probe"), 1000);
    In in;
    in.now = 1000;
    Check("run: no friend: a group", r.Step(in) == Do::AskGroup && r.seed() == 0);
    in.now = 2000;
    Check("run: waits for it", r.Step(in) == Do::None);
    in.groupPlaced = true;
    in.groupM = 140;
    in.now = 100000;
    Check("run: far from the group: no other", r.Step(in) == Do::None);
    in.groupM = 40;
    r.Step(in);
    in.now += kGroupMeetMs + 1;
    Check("run: met, no friend: the next group", r.Step(in) == Do::AskGroup && r.seed() == 1);
    in.groupPlaced = false;
    in.groupStuck = true;
    in.now += 1;
    Check("run: stuck: the next", r.Step(in) == Do::AskGroup && r.seed() == 2);
    in.groupStuck = false;
    in.friendNear = true;
    in.now += 1;
    Check("run: a friend: a copy", r.Step(in) == Do::Copy && r.phase() == Phase::Waiting);
    r.CopyRefused(in.now);
    Check("run: refused: again", r.Step(in) == Do::Copy);
    in.appeared = true;
    in.now += 5000;
    Check("run: came", r.Step(in) == Do::Check);
    in.now += 500;
    Check("run: not a second yet", r.Step(in) == Do::None);
    in.now += 500;
    Check("run: judged", r.Step(in) == Do::Judge);
    Check("run: stands", r.Step(in) == Do::Stand && r.phase() == Phase::Standing);
    in.now += kStandMs - 1;
    Check("run: a minute", r.Step(in) == Do::None);
    in.now += 1;
    Check("run: then beside", r.Step(in) == Do::Beside);
    in.enemiesNear = true;
    in.now += 1000;
    Check("run: fights on", r.Step(in) == Do::None);
    in.fightDone = true;
    Check("run: over", r.Step(in) == Do::Finish && r.phase() == Phase::Off && r.Step(in) == Do::None);

    // The ways out: each finishes once.
    auto fresh = [](In* i) {
        Run x;
        *i = In{};
        i->now = 10;
        x.Start(Parse("probe"), 10);
        i->friendNear = true;
        x.Step(*i);
        return x;
    };
    In o;
    Run a = fresh(&o);
    o.stop = true;
    Check("out: the word taken out", a.Step(o) == Do::Finish);
    a = fresh(&o);
    o.otherWorld = true;
    Check("out: a load", a.Step(o) == Do::Finish);
    a = fresh(&o);
    o.play = false;
    Check("out: a short pause is not", a.Step(o) == Do::None);
    o.now += kPausedMostMs + 1;
    Check("out: a long one is", a.Step(o) == Do::Finish);
    a = fresh(&o);
    o.gone = true;
    Check("out: never came", a.Step(o) == Do::Finish);
    a = fresh(&o);
    o.now += kAppearMostMs + 1;
    Check("out: too late", a.Step(o) == Do::Finish);
    a = fresh(&o);
    o.appeared = true;
    a.Step(o);
    o.now += kCheckMs;
    a.Step(o);
    o.hostile = true;
    Check("out: hostile is sent away, never stood", a.Step(o) == Do::Finish && std::strstr(a.why(), "hostile") != nullptr);
    a = fresh(&o);
    for (int i = 0; i < kMostCopies - 1; ++i) {
        a.CopyRefused(o.now);
        a.Step(o);
    }
    a.CopyRefused(o.now);
    Check("out: no copy after three", a.Step(o) == Do::Finish);

    Run n;
    n.Start(Parse("probe noseed"), 5);
    In q;
    q.now = 5;
    Check("noseed: only looks", n.Step(q) == Do::None && n.seed() == -1);
    q.now = 5 + kLookMostMs + 1;
    Check("noseed: until the time is over", n.Step(q) == Do::Finish);
    Run g;
    g.Start(Parse("probe ronin"), 5);
    q.now = 5;
    g.Step(q);
    q.now += kGroupWaitMs + 1;
    Check("out: the only group never drawn", g.Step(q) == Do::Finish);
}

}  // namespace

int main() {
    TestAsk();
    TestCraft();
    TestDonors();
    TestFile();
    TestPlaces();
    TestVerdicts();
    TestRun();
    TestTurned();
    TestWatch();
    std::printf("craft_bank_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
