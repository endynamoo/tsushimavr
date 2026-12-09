// Offline checks for overrun.txt (src/game/Overrun.h): the words and parts, the save-safety gate,
// which locations' camps flip (fresh, freed, never towns or story), which systemic pools and
// archetypes are friendly, the garrison's rules and the state file.
//
//   build\bin\overrun_selftest.exe

#include <cmath>
#include <cstdio>
#include <string>

#include "game/Overrun.h"

using namespace tsv::overrun;
namespace fo = tsv::fortress;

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

fo::Candidate Camp(int32_t kind, int32_t msnk, int32_t state, int32_t occupied = 1) {
    fo::Candidate c;
    c.key = 0x1234;
    c.kind = kind;
    c.occupied = occupied;
    c.occ.set = c.occ.read = true;
    c.occ.id = 0x1234;
    c.occ.msnk = msnk;
    c.occ.state = state;
    c.occ.graphOk = true;
    return c;
}

void TestParse() {
    int bad = -1;
    Settings s = Parse("", false, &bad);
    Check("parse: no file is off", !s.on && bad == 0);
    s = Parse("", true, &bad);
    Check("parse: an empty file runs every part",
          s.on && s.Camps() && s.Towns() && s.Pools() && s.Peds() && !s.dry && !s.allowOriginalSave);
    s = Parse("camps towns no_friendlies\n", true, &bad);
    Check("parse: the shipped text runs every part", s.Camps() && s.Towns() && s.Pools() && s.Peds() && bad == 0);
    s = Parse("towns\n", true);
    Check("parse: naming a part runs only it", s.Towns() && !s.Camps() && !s.Pools() && !s.Peds());
    s = Parse("camps pools", true);
    Check("parse: pools alone, no peds", s.Camps() && s.Pools() && !s.Peds() && !s.Towns());
    s = Parse("no_friendlies", true);
    Check("parse: no_friendlies is pools and peds", s.Pools() && s.Peds() && !s.Camps() && !s.Towns());
    s = Parse("OFF camps", true);
    Check("parse: off wins", !s.on && !s.Camps());
    s = Parse("dry allow_original_save redo ronin # a comment camps\n", true, &bad);
    Check("parse: flags", s.dry && s.allowOriginalSave && s.redo && s.ronin && bad == 0);
    Check("parse: a comment is no part", s.Camps() && s.Towns());
    s = Parse("range 120 host 2000 size 20 oni 3 again 5", true, &bad);
    Check("parse: numbers clamped", s.rangeM == 120.0f && s.hostM == 1000.0f && s.size == 12 && s.oni == 3 &&
                                        s.againMs == 60000 && bad == 0);
    s = Parse("size 2 oni 5", true);
    Check("parse: oni never more than size", s.size == 2 && s.oni == 2);
    s = Parse("kinds 0 25 towns", true);
    Check("parse: kinds", s.kinds.size() == 2 && s.GarrisonKind(0) && s.GarrisonKind(25) && !s.GarrisonKind(2) &&
                              s.Towns());
    s = Parse("bogus range x", true, &bad);
    Check("parse: unknown words counted", bad == 2 && s.rangeM == 200.0f);
    s = Parse("\xEF\xBB\xBFtowns", true, &bad);
    Check("parse: a UTF-8 mark", s.Towns() && !s.Camps() && bad == 0);
    Check("describe", Describe(Parse("", true)).find("camps ON") != std::string::npos &&
                          Describe(Parse("", false)) == "off");
    s = Parse("", true);
    Check("parse: refill on by default, map off", s.Refill() && !s.Map() && s.refillMs == 20000 &&
                                                       s.refillNearM == 60.0f && s.refillCap == 12);
    s = Parse("camps towns no_friendlies\n", true);
    Check("parse: the shipped text refills, no map", s.Refill() && !s.Map());
    s = Parse("towns map refill 2 refill_near 2000 refill_cap 500", true, &bad);
    Check("parse: map and refill numbers clamped", s.Map() && s.refillMs == 5000 && s.refillNearM == 1000.0f &&
                                                       s.refillCap == 100 && bad == 0);
    s = Parse("towns no_refill map", true);
    Check("parse: no_refill", !s.Refill() && s.Map());
    s = Parse("towns refill_cap 0", true);
    Check("parse: a cap of 0 is no refill", !s.Refill());
    s = Parse("camps map", true);
    Check("parse: map needs towns", !s.Map());
    s = Parse("refill", true, &bad);
    Check("parse: refill without a number counted", bad == 1 && s.refillMs == 20000);
    Check("describe: refill and map", Describe(Parse("towns map", true)).find("map ON") != std::string::npos &&
                                          Describe(Parse("towns no_refill", true)).find("refill off") != std::string::npos);
}

void TestGate() {
    Check("gate: the mod's save writes", SaveGate(true, true, false).write);
    Check("gate: the game's own save does not", !SaveGate(true, false, false).write);
    Check("gate: the game's own save, allowed", SaveGate(true, false, true).write);
    Check("gate: no mod save in the build does not", !SaveGate(false, false, false).write);
    Check("gate: no mod save in the build, allowed", SaveGate(false, false, true).write);
    Check("gate: says why", std::string(SaveGate(false, false, false).why).find("allow_original_save") != std::string::npos);
}

void TestCamps() {
    using fo::kFarmstead;
    using fo::kRoadblock;
    using fo::kWarcamp;
    Check("camps: a fresh warcamp", PlanCamp(Camp(kWarcamp, fo::kMsnkWarcamp, 0), false).why == CampWhy::Fresh);
    Check("camps: a locked farmstead", PlanCamp(Camp(kFarmstead, fo::kMsnkFarmstead, 1), false).why == CampWhy::Fresh);
    Check("camps: a fresh request is the liberation only",
          PlanCamp(Camp(kRoadblock, fo::kMsnkRoadblock, 0), false).occ &&
              !PlanCamp(Camp(kRoadblock, fo::kMsnkRoadblock, 0), false).notOcc);
    Check("camps: available is occupied already", PlanCamp(Camp(kWarcamp, fo::kMsnkWarcamp, 2), true).why == CampWhy::InPlay);
    Check("camps: active is occupied already", PlanCamp(Camp(kWarcamp, fo::kMsnkWarcamp, 3), true).why == CampWhy::InPlay);
    Check("camps: a town never", PlanCamp(Camp(fo::kTown, fo::kMsnkGold, 0), true).why == CampWhy::NotCamp);
    Check("camps: a castle never", PlanCamp(Camp(fo::kCastle, fo::kMsnkSilver, 4, 0), true).why == CampWhy::NotCamp);
    Check("camps: a shrine never", PlanCamp(Camp(7, fo::kMsnkWarcamp, 0), true).why == CampWhy::NotCamp);
    Check("camps: a camp with a story mission never",
          PlanCamp(Camp(kWarcamp, fo::kMsnkGold, 0), true).why == CampWhy::StoryOrActivity);
    Check("camps: a camp with the wrong camp mission never",
          PlanCamp(Camp(kWarcamp, fo::kMsnkFarmstead, 0), true).why == CampWhy::StoryOrActivity);
    fo::Candidate c = Camp(kWarcamp, fo::kMsnkWarcamp, 0);
    c.shared = true;
    Check("camps: shared left", PlanCamp(c, true).why == CampWhy::Shared);
    // Bout 256: Iki's roadblocks asked Available started the Iki expansion through their rules.
    for (const tsv::ikigate::Named& n : tsv::ikigate::kCamps) {
        fo::Candidate iki = Camp(kRoadblock, fo::kMsnkRoadblock, 0);
        iki.key = iki.occ.id = n.id;
        Check("camps: an Iki camp never (fresh)", PlanCamp(iki, true).why == CampWhy::Iki && !PlanCamp(iki, true).occ);
        iki.occ.state = 4;
        iki.occupied = 0;
        Check("camps: an Iki camp never (freed)", PlanCamp(iki, true).why == CampWhy::Iki);
    }
    fo::Candidate monkey = Camp(kRoadblock, fo::kMsnkRoadblock, 0);
    monkey.key = monkey.occ.id = 0x2730C68A28A99CF0ull;  // m_rb_iki_monkey_rock_overlook (bout 256)
    Check("camps: bout 256's Iki roadblock never", PlanCamp(monkey, false).why == CampWhy::Iki);
    Check("camps: the Iki reason's text", std::string(CampWhyText(CampWhy::Iki)).find("Iki") != std::string::npos);
    fo::Candidate tsu = Camp(kRoadblock, fo::kMsnkRoadblock, 0);
    tsu.key = tsu.occ.id = 0x31649C0B2B8D3F1Bull;  // m_rb_toy_moss_light: a Tsushima roadblock
    Check("camps: a Tsushima roadblock still fresh", PlanCamp(tsu, false).why == CampWhy::Fresh);
    c = Camp(kWarcamp, fo::kMsnkWarcamp, 0);
    c.occ.graphOk = false;
    Check("camps: no graph task", PlanCamp(c, true).why == CampWhy::NoGraphTask);
    c = Camp(kWarcamp, fo::kMsnkWarcamp, 0);
    c.occ.read = false;
    Check("camps: unread left", PlanCamp(c, true).why == CampWhy::Unreadable);
    c = Camp(kWarcamp, fo::kMsnkWarcamp, 0);
    c.occ.set = false;
    Check("camps: no task", PlanCamp(c, true).why == CampWhy::NoTask);
    // Freed camps.
    c = Camp(kWarcamp, fo::kMsnkWarcamp, 4, 0);
    Check("camps: freed, put back once", PlanCamp(c, true).why == CampWhy::Retake && PlanCamp(c, true).occ);
    Check("camps: freed, already put back on this save", PlanCamp(c, false).why == CampWhy::RetakeDone);
    c.notOcc.set = c.notOcc.read = c.notOcc.graphOk = true;
    c.notOcc.msnk = fo::kMsnkAmbient;
    c.notOcc.state = 2;
    Check("camps: freed, its Ambient lowered too", PlanCamp(c, true).notOcc);
    c.notOcc.msnk = fo::kMsnkGold;
    Check("camps: freed, a story NotOccupied left", PlanCamp(c, true).why == CampWhy::OddAmbient);
    c = Camp(kWarcamp, fo::kMsnkWarcamp, 4, 1);
    Check("camps: complete yet occupied on the map left", PlanCamp(c, true).why == CampWhy::Unreadable);
}

void TestState() {
    State s;
    s.retaken.insert(SaveKey("C:\\Games\\GoT\\TsushimaVR Save\\123\\"));
    s.peds.insert(0xABCDEF0123ull);
    const State t = ParseState(StateText(s));
    Check("state: round trip", t.retaken == s.retaken && t.peds == s.peds);
    Check("state: a save key has no blanks", SaveKey("a b\nc").find(' ') == std::string::npos &&
                                                 SaveKey("a b\nc").find('\n') == std::string::npos);
    Check("state: an empty key", SaveKey("") == "-");
    const State u = ParseState("ped 0x0\nped zz\nretaken \nretaken x\r\n# c\n");
    Check("state: junk ignored", u.peds.empty() && u.retaken.size() == 1 && u.retaken.count("x"));
}

void TestPools() {
    const uint32_t japanese = 1u << 0, tertiary = 1u << 1, mongol = 1u << 3, ronin = 1u << 11,
                   hut = 1u << 19, prey = 1u << 16;
    Check("pools: villagers", JudgePool(japanese | tertiary, 3, false) == PoolWhy::Friendly);
    Check("pools: the hut builder", JudgePool(hut, 1, false) == PoolWhy::Friendly);
    Check("pools: Mongols left", JudgePool(mongol, 4, false) == PoolWhy::Hostile);
    Check("pools: mixed left", JudgePool(japanese | mongol, 4, false) == PoolWhy::Mixed);
    Check("pools: villagers and animals left", JudgePool(japanese | prey, 4, false) == PoolWhy::Mixed);
    Check("pools: ronin not friendly by default", JudgePool(ronin, 2, false) == PoolWhy::Hostile);
    Check("pools: ronin friendly with the word", JudgePool(ronin | japanese, 2, true) == PoolWhy::Friendly);
    Check("pools: already 0", JudgePool(japanese, 0, false) == PoolWhy::Capped);
    Check("pools: a bad cap", JudgePool(japanese, -1, false) == PoolWhy::BadCap &&
                                  JudgePool(japanese, 5000, false) == PoolWhy::BadCap);
    Check("pools: none", JudgePool(0, 2, false) == PoolWhy::NoEncounters);
    // The dead are never capped (battlefield.txt opens their pool up): JapaneseDead alone, any
    // *Dead kind, with `ronin` too, and the dead don't make a friendly pool mixed.
    const uint32_t jdead = 1u << 2, mdead = 1u << 6, bdead = 1u << 10, rdead = 1u << 14;
    Check("pools: JapaneseDead left", JudgePool(jdead, 8, false) == PoolWhy::Dead);
    Check("pools: every dead kind left", JudgePool(jdead | mdead | bdead | rdead, 2, false) == PoolWhy::Dead &&
                                             JudgePool(rdead, 2, true) == PoolWhy::Dead);
    Check("pools: no dead kind is friendly", (FriendlyMask(false) & (jdead | mdead | bdead | rdead)) == 0 &&
                                                 (FriendlyMask(true) & (jdead | mdead | bdead | rdead)) == 0);
    Check("pools: villagers and their dead still capped", JudgePool(japanese | jdead, 3, false) == PoolWhy::Friendly);
    Check("pools: Mongols and their dead left", JudgePool(mongol | mdead, 3, false) == PoolWhy::Hostile);
    Check("pools: ronin with the word, not their dead",
          JudgePool(ronin, 2, true) == PoolWhy::Friendly && JudgePool(ronin | rdead, 2, true) == PoolWhy::Friendly);
    Check("pools: the dead's reason has a text", std::string(PoolWhyText(PoolWhy::Dead)).find("dead") != std::string::npos);
}

void TestPeds() {
    Check("peds: PedMale", CivilianArchetype(14));
    Check("peds: PedFemale", CivilianArchetype(15));
    Check("peds: not a samurai", !CivilianArchetype(13));
    Check("peds: not a Mongol", !CivilianArchetype(0));
    Check("peds: not a ronin", !CivilianArchetype(46));
    Check("peds: not the hero", !CivilianArchetype(12));
    Check("peds: not unknown", !CivilianArchetype(-1) && !CivilianArchetype(500));
    int civil = 0;
    for (int a = 0; a < tsv::animal::kArchetypes; ++a) civil += CivilianArchetype(a) ? 1 : 0;
    Check("peds: only the two", civil == 2);
    Check("peds: refused", RefuseKind(true, false, true, true));
    Check("peds: off", !RefuseKind(false, false, true, true));
    Check("peds: dry", !RefuseKind(true, true, true, true));
    Check("peds: the game said no already", !RefuseKind(true, false, false, true));
    Check("peds: not learned", !RefuseKind(true, false, true, false));
}

void TestGarrison() {
    Settings s = Parse("", true);  // range 200, again 600 s
    Garrison g;
    Check("garrison: far idle", NextGarrison(g, 500.0f, 1000, s) == GStep::Idle);
    Check("garrison: near starts", NextGarrison(g, 150.0f, 2000, s) == GStep::Start);
    g.active = true;
    g.wanted = 6;
    Check("garrison: fills while near", NextGarrison(g, 150.0f, 3000, s) == GStep::Fill);
    Check("garrison: just outside range, not left", NextGarrison(g, 220.0f, 3500, s) == GStep::Idle);
    Check("garrison: left", NextGarrison(g, 300.0f, 4000, s) == GStep::Left && g.leftMs == 4000);
    Check("garrison: away, waiting", NextGarrison(g, 300.0f, 100000, s) == GStep::Idle);
    Check("garrison: back resets the wait", NextGarrison(g, 100.0f, 200000, s) == GStep::Fill && g.leftMs == 0);
    NextGarrison(g, 300.0f, 300000, s);
    Check("garrison: away long enough rearms", NextGarrison(g, 300.0f, 300000 + 600000, s) == GStep::Rearm &&
                                                   !g.active && !g.done);
    Check("garrison: and starts again", NextGarrison(g, 100.0f, 1000000, s) == GStep::Start);
    Garrison f;
    f.active = true;
    f.wanted = 3;
    Check("fill: due", FillDue(f, 10000));
    f.lastMakeMs = 9800;
    Check("fill: the gap", !FillDue(f, 10000));
    f.made = 3;
    Check("fill: full", !FillDue(f, 20000));
    f.made = 0;
    f.failures = kGarrisonFailures;
    Check("fill: gives up", !FillDue(f, 20000));
    int oni = 0;
    for (int i = 0; i < 6; ++i) oni += OniMember(i, 6, 2) ? 1 : 0;
    Check("oni share: 2 of 6", oni == 2 && !OniMember(0, 6, 2));
    oni = 0;
    for (int i = 0; i < 6; ++i) oni += OniMember(i, 6, 0) ? 1 : 0;
    Check("oni share: none", oni == 0);
    Check("oni share: all", OniMember(0, 3, 3) && OniMember(2, 3, 5));
    Host hosts[4];
    const float place[3] = {0, 0, 0};
    hosts[0] = Host{0x10, 0x11, {25000, 0, 0}, false};  // 250 m
    hosts[1] = Host{0x20, 0x21, {40000, 0, 0}, false};  // 400 m
    hosts[2] = Host{0x30, 0x31, {5000, 0, 0}, true};    // 50 m, hosting
    hosts[3] = Host{0x40, 0, {1000, 0, 0}, false};      // no donor
    Check("host: nearest free one within range", ChooseHost(hosts, 4, place, 300.0f) == 0);
    Check("host: none within range", ChooseHost(hosts, 4, place, 200.0f) == -1);
    Check("host: none", ChooseHost(hosts, 0, place, 300.0f) == -1);
    Check("kinds: towns, hubs and castles", s.GarrisonKind(0) && s.GarrisonKind(2) && s.GarrisonKind(25) &&
                                                !s.GarrisonKind(5) && !s.GarrisonKind(7));

    // The view: yaw 0 looks along +X; 60 degrees each side.
    const float eye[3] = {0, 0, 0};
    const float ahead[3] = {10000, 0, 0}, side[3] = {0, 10000, 0}, behind[3] = {-10000, 0, 0};
    const float edge[3] = {10000, 15000, 0};  // about 56 degrees: in view
    Check("view: ahead", InView(ahead, eye, 0.0f));
    Check("view: to the side is not", !InView(side, eye, 0.0f));
    Check("view: behind is not", !InView(behind, eye, 0.0f));
    Check("view: near the edge", InView(edge, eye, 0.0f));
    Check("view: turned round", InView(behind, eye, 3.14159f) && !InView(ahead, eye, 3.14159f));
    Check("view: wraps", InView(ahead, eye, 6.2831853f));
    const float nan3[3] = {NAN, 0, 0};
    Check("view: unknown counts as seen", InView(nan3, eye, 0.0f));
    // Refill.
    Garrison r;
    r.active = r.done = true;
    r.roster = 0x100;
    r.wanted = 6;
    r.refillAtMs = 100000;
    const uint64_t t = 100000 + 20000;
    Check("refill: due", RefillCheck(r, 4, 120.0f, true, false, t, s) == RefillWhy::Due);
    Check("refill: full", RefillCheck(r, 6, 120.0f, true, false, t, s) == RefillWhy::Full);
    Check("refill: too near", RefillCheck(r, 4, 59.0f, true, false, t, s) == RefillWhy::TooNear);
    Check("refill: at 60 m", RefillCheck(r, 4, 60.0f, true, false, t, s) == RefillWhy::Due);
    Check("refill: at 200 m", RefillCheck(r, 4, 200.0f, true, false, t, s) == RefillWhy::Due);
    Check("refill: too far", RefillCheck(r, 4, 201.0f, true, false, t, s) == RefillWhy::TooFar);
    Check("refill: in view", RefillCheck(r, 4, 120.0f, true, true, t, s) == RefillWhy::InView);
    Check("refill: no view", RefillCheck(r, 4, 120.0f, false, false, t, s) == RefillWhy::NoView);
    Check("refill: the wait", RefillCheck(r, 4, 120.0f, true, false, t - 1, s) == RefillWhy::Wait);
    r.refills = 12;
    Check("refill: capped", RefillCheck(r, 0, 120.0f, true, false, t, s) == RefillWhy::Capped);
    r.refills = 0;
    r.refillFailures = kRefillFailures;
    Check("refill: gives up after failures", RefillCheck(r, 0, 120.0f, true, false, t, s) == RefillWhy::Capped);
    r.refillFailures = 0;
    r.hostGone = true;
    Check("refill: host gone", RefillCheck(r, 0, 120.0f, true, false, t, s) == RefillWhy::HostGone);
    r.hostGone = false;
    r.done = false;
    Check("refill: not while still being made", RefillCheck(r, 0, 120.0f, true, false, t, s) == RefillWhy::NotStanding);
    r.done = true;
    Check("refill: off", RefillCheck(r, 0, 120.0f, true, false, t, Parse("towns no_refill", true)) == RefillWhy::Off);
    Settings wide = Parse("range 300 refill 5", true);
    Check("refill: follows range and refill", RefillCheck(r, 0, 280.0f, true, false, 100000 + 5000, wide) == RefillWhy::Due);
    Check("refill oni: short of the share", RefillOni(1, 2) && !RefillOni(2, 2) && !RefillOni(0, 0));
    // A rearm forgets the refills.
    Garrison q;
    q.active = q.done = true;
    q.refills = 5;
    q.refillFailures = 2;
    q.hostGone = true;
    NextGarrison(q, 300.0f, 1000, s);
    NextGarrison(q, 300.0f, 1000 + 600000, s);
    Check("refill: a rearm forgets", q.refills == 0 && q.refillFailures == 0 && !q.hostGone);
    for (int w = 0; w < static_cast<int>(RefillWhy::Count); ++w) {
        Check("refill: every reason has words", std::string(RefillWhyText(static_cast<RefillWhy>(w))) != "?");
    }
}

void TestSummary() {
    Tally a, b;
    Check("tally: same", Same(a, b));
    b.oniMade = 1;
    Check("tally: changed", !Same(a, b));
    Check("summary", SummaryLine(b).find("1 Oni made") != std::string::npos);
    b.refilled = 2;
    b.mapMarkers = 3;
    Check("tally: refill changes it", !Same(a, b));
    Check("summary: refill and map", SummaryLine(b).find("2 put back") != std::string::npos &&
                                         SummaryLine(b).find("map 3 markers") != std::string::npos);
}

}  // namespace

int main() {
    TestParse();
    TestGate();
    TestCamps();
    TestState();
    TestPools();
    TestPeds();
    TestGarrison();
    TestSummary();
    std::printf("overrun_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
