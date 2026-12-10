// Offline checks for the story stamp, step A (src/game/StoryStamp.h): story.txt's stamp words,
// the new-game guard (a just-started new game passes; a played save, the title's last save, a
// beach under way, another build and an unsettled new game do not), the settle time, the request
// list (counts, order, the rows left none, the gear rows kept, gifts on and off, nothing asked
// twice), the temple sent back, the check afterwards, and the backup's name and folder.
//
//   build\bin\story_stamp_selftest.exe

#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include "game/StoryProbe.h"
#include "game/StoryStamp.h"

using namespace tsv::storystamp;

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

// A made-up graph shaped as the game's: each listed mission with its row count (its leave rows
// first, then made-up ids), the temple, the loose and gift tasks, the stone stance, and filler.
// As a new game just after its first second: m_gp_invasion Active with t_init complete.
struct Fake {
    std::vector<Row> rows;
    uint64_t next = 0x1000;

    void Add(uint64_t id, uint64_t mission, int16_t slot, int32_t graph, int32_t row) {
        Row r;
        r.word = static_cast<uint32_t>(rows.size());
        r.id = id;
        r.mission = mission;
        r.slot = slot;
        r.graph = graph;
        r.row = row;
        rows.push_back(r);
    }
};

Fake NewGame() {
    Fake f;
    f.Add(0, 0, -1, kUnread, kUnread);  // word 0: an empty word
    for (int i = 0; i < 5; ++i) f.Add(f.next++, 0, -1, kUnread, kRowNone);  // filler
    f.Add(kStoneStance.id, 0, -1, kUnread, kRowComplete);
    for (size_t m = 0; m < kMissionCount; ++m) {
        const MissionPlan& p = kMissions[m];
        const int16_t slot = static_cast<int16_t>(300 + m);
        const int32_t state = m == kInvasion ? kActive : kUnavailable;
        for (int i = 0; i < p.rows; ++i) {
            const uint64_t id = static_cast<size_t>(i) < p.leaveCount ? p.leave[i].id : f.next++;
            const int32_t row = m == kInvasion && i == p.rows - 1 ? kRowComplete : kRowNone;
            f.Add(id, p.id, slot, state, row);
        }
    }
    for (int i = 0; i < 11; ++i) f.Add(f.next++, kTemple.id, 299, kUnavailable, kRowNone);
    for (const Named& n : kLoose) f.Add(n.id, 0, -1, kUnread, kRowNone);
    for (const Named& n : kGifts) f.Add(n.id, 0, -1, kUnread, n.id == kGifts[0].id ? 1 : kRowNone);
    // A later story mission, never touched.
    for (int i = 0; i < 4; ++i) f.Add(f.next++, 0x5555, 400, kUnavailable, kRowNone);
    return f;
}

void SetMission(Fake* f, uint64_t mission, int32_t graph, int32_t row) {
    for (Row& r : f->rows) {
        if (r.mission != mission) continue;
        r.graph = graph;
        if (row != kUnread) r.row = row;
    }
}

Row* Loose(Fake* f, uint64_t id) {
    for (Row& r : f->rows) {
        if (r.id == id && r.mission == 0) return &r;
    }
    return nullptr;
}

void TestWords() {
    using tsv::storyprobe::Parse;
    int bad = -1;
    Check("words: no file, no stamp", !Parse("stamp", false, &bad).stamp);
    Check("words: stamp", Parse("stamp", true, &bad).stamp && bad == 0);
    Check("words: stamp alone has no gifts (0.2)", !Parse("stamp", true, &bad).gifts);
    Check("words: stamp gifts", Parse("stamp gifts", true, &bad).gifts);
    Check("words: stamp is not the probe", !Parse("stamp", true, &bad).probe);
    Check("words: nogifts", !Parse("stamp nogifts", true, &bad).gifts && bad == 0);
    Check("words: gifts after nogifts", Parse("nogifts gifts stamp", true, &bad).gifts);
    Check("words: dry", Parse("stamp dry", true, &bad).dry && bad == 0);
    const auto off = Parse("probe stamp dry off", true, &bad);
    Check("words: off turns the stamp off", !off.stamp && !off.dry && !off.probe);
    Check("words: case-blind STAMP", Parse("STAMP", true, &bad).stamp);
    Check("words: probe and stamp", Parse("probe voices stamp", true, &bad).probe &&
                                        Parse("probe voices stamp", true, &bad).stamp && bad == 0);
    Parse("stamp stamps", true, &bad);
    Check("words: stamps is not a word", bad == 1);
}

void TestGuard() {
    Fake f = NewGame();
    GuardResult g = Guard(f.rows);
    Check("guard: a just-started new game passes", g.newGame);
    Check("guard: empty graph", !Guard({}).newGame);

    {  // the title's graph is the last save's: the prologue complete
        Fake p = NewGame();
        for (const MissionPlan& m : kMissions) SetMission(&p, m.id, kComplete, kRowComplete);
        Check("guard: a played save does not pass", !Guard(p.rows).newGame);
    }
    {  // the owner's mid-prologue save: occupation Active
        Fake p = NewGame();
        SetMission(&p, kMissions[kInvasion].id, kComplete, kRowComplete);
        SetMission(&p, kMissions[1].id, kComplete, kRowComplete);
        SetMission(&p, kMissions[2].id, kActive, kUnread);
        Check("guard: a save in the occupation does not pass", !Guard(p.rows).newGame);
    }
    {  // the beach under way
        Fake p = NewGame();
        int n = 0;
        for (Row& r : p.rows) {
            if (r.mission == kMissions[kInvasion].id && n < kMostEarlyRows) {  // + the one complete already
                r.row = kRowComplete;
                ++n;
            }
        }
        Check("guard: the beach under way does not pass", !Guard(p.rows).newGame);
        int m = 0;
        for (Row& r : p.rows) {
            if (r.mission == kMissions[kInvasion].id && r.row == kRowComplete && m++ == 0) r.row = kRowNone;
        }
        Check("guard: four early rows still pass", Guard(p.rows).newGame);
    }
    {  // another build: a row more
        Fake p = NewGame();
        p.Add(p.next++, kMissions[3].id, 303, kUnavailable, kRowNone);
        g = Guard(p.rows);
        Check("guard: another row count does not pass", !g.newGame &&
                                                         g.why.find("another game build") != std::string::npos);
    }
    {  // the starting rows not set yet
        Fake p = NewGame();
        Loose(&p, kStoneStance.id)->row = 1;
        Check("guard: before the new game's rows settle", !Guard(p.rows).newGame);
    }
    {  // the open world entered
        Fake p = NewGame();
        Loose(&p, kLoose[kOpenWorldStart].id)->row = kRowComplete;
        Check("guard: t_open_world_start done", !Guard(p.rows).newGame);
    }
    {  // the temple open
        Fake p = NewGame();
        SetMission(&p, kTemple.id, kAvailable, kUnread);
        Check("guard: the temple available", !Guard(p.rows).newGame);
    }
    {  // the systemics switch on
        Fake p = NewGame();
        SetMission(&p, kMissions[kMissionCount - 1].id, kAvailable, kUnread);
        Check("guard: the systemics switch available", !Guard(p.rows).newGame);
    }
    {  // invasion not active (the title's graph of a fresh folder, say)
        Fake p = NewGame();
        SetMission(&p, kMissions[kInvasion].id, kAvailable, kUnread);
        Check("guard: the beach only available", !Guard(p.rows).newGame);
    }
    {
        Settle s;
        Check("settle: not at once", !s.Update(true, 1000));
        Check("settle: not before 3 s", !s.Update(true, 1000 + kSettleMs - 1));
        Check("settle: after 3 s", s.Update(true, 1000 + kSettleMs));
        Check("settle: a miss restarts", !s.Update(false, 5000) && !s.Update(true, 6000) &&
                                             !s.Update(true, 6000 + kSettleMs - 1) &&
                                             s.Update(true, 6000 + kSettleMs));
    }
}

void TestPlan() {
    Fake f = NewGame();
    const Plan p = MakePlan(f.rows, true);
    // The played save's pattern: 254 rows over the 8 missions + 4 of the switch, one already
    // complete (the invasion's last fake row).
    int expectRows = 0;
    for (const MissionPlan& m : kMissions) expectRows += m.rows - static_cast<int>(m.leaveCount);
    Check("plan: 254 prologue rows + 4 of the switch", expectRows == 258);
    Check("plan: rows asked (one already complete)", p.rows == expectRows - 1 && p.already == 1);
    Check("plan: 9 missions", p.missions == static_cast<int>(kMissionCount));
    Check("plan: 7 loose", p.loose == static_cast<int>(Count(kLoose)));
    Check("plan: 17 gifts", p.gifts == static_cast<int>(Count(kGifts)));
    Check("plan: about 270 without gifts", p.rows + p.missions + p.loose == 273);
    Check("plan: nothing missing", p.missing.empty());
    Check("plan: the size", p.requests.size() == static_cast<size_t>(p.rows + p.missions + p.loose + p.gifts));

    std::set<uint32_t> words;
    std::set<uint64_t> missions;
    bool twice = false, leaveAsked = false, order = true, missionLast = true, later = false;
    int lastGroup = -1;
    for (size_t i = 0; i < p.requests.size(); ++i) {
        const Request& q = p.requests[i];
        if (q.group < lastGroup) order = false;
        lastGroup = q.group;
        if (q.kind == Kind::Mission) {
            twice = twice || !missions.insert(q.id).second;
            // the mission after its rows: the next request is another group
            if (i + 1 < p.requests.size() && p.requests[i + 1].group == q.group) missionLast = false;
            continue;
        }
        twice = twice || !words.insert(q.word).second;
        for (const MissionPlan& m : kMissions) {
            if (q.mission == m.id && detail::InList(m.leave, m.leaveCount, q.id)) leaveAsked = true;
        }
        later = later || q.mission == 0x5555 || q.mission == kTemple.id;
        if (q.code != kAskComplete) order = false;
    }
    Check("plan: nothing asked twice", !twice);
    Check("plan: no row left none is asked", !leaveAsked);
    Check("plan: groups in story order", order);
    Check("plan: each mission after its rows", missionLast);
    Check("plan: later story and the temple untouched", !later);

    // The gear rows are kept (the beta starts armed); the temporary gear is left none.
    bool tempGear = false;
    for (const Named& n : kLeave_gp_invasion) tempGear = tempGear || std::string(n.name) == "t_give_temp_gear_nosave";
    Check("plan: the temporary beach gear stays none", tempGear);
    bool armourLeft = false;
    for (const Named& n : kLeave_gp_occupation) {
        const std::string s = n.name;
        armourLeft = armourLeft || s == "t_fade_out_and_equip_armor" || s == "t_collect_armor" ||
                     s == "t_inside_armory_collect_katana";
    }
    Check("plan: armour and katana rows are not left out", !armourLeft);
    bool heroGear = false;
    for (const Named& n : kLeave_gp_storm) heroGear = heroGear || std::string(n.name) == "t_hero_gear";
    Check("plan: the storm's t_hero_gear stays none (as the save)", heroGear);
    bool horse = true;
    for (const Named& n : kLeave_gp_escape) horse = horse && std::string(n.name) != "t_picked_black_horse";
    Check("plan: one horse picked (black)", horse && Count(kLeave_gp_escape) == 6);

    const Plan none = MakePlan(f.rows, false);
    Check("plan: nogifts has no gifts", none.gifts == 0 &&
                                            none.requests.size() == p.requests.size() - Count(kGifts));
    Check("plan: groups", p.groups == kGiftGroup + 1 && none.groups == kLooseGroup + 1);

    // A gift already earned is not asked again.
    Fake g = NewGame();
    Loose(&g, kGifts[1].id)->row = kRowComplete;
    Check("plan: an earned gift is skipped", MakePlan(g.rows, true).gifts == p.gifts - 1);

    // A missing loose task is named.
    Fake m = NewGame();
    Loose(&m, kLoose[0].id)->id = 0x77;
    const Plan mp = MakePlan(m.rows, true);
    Check("plan: a missing task is named", mp.missing.size() == 1 && mp.missing[0] == kLoose[0].name);

    // The temple is never asked back (bout 253: that rolled the story back to the training
    // flashback), not even when a rule opened it.
    Fake t = NewGame();
    SetMission(&t, kTemple.id, kAvailable, kUnread);
    bool temple = false;
    for (const Request& q : MakePlan(t.rows, true).requests) {
        temple = temple || q.id == kTemple.id || q.mission == kTemple.id || q.kind == Kind::Back;
    }
    Check("temple: an open temple is left as it is", !temple);
}

void TestVerify() {
    Fake before = NewGame();
    const Plan p = MakePlan(before.rows, true);
    Fake after = before;
    for (const Request& q : p.requests) {
        if (q.kind == Kind::Mission) SetMission(&after, q.id, kComplete, kUnread);
        else after.rows[q.word].row = kRowComplete;
    }
    const Readback checkAll = Verify(before.rows, after.rows, p.requests);
    Check("verify: all took", checkAll.missed.empty() &&
                                   checkAll.took == static_cast<int>(p.requests.size()));
    Check("verify: nothing unasked", checkAll.unasked.empty() && checkAll.unaskedMissions.empty());

    // One row refused, one mission left Active, and the rules ran: a left-none row went
    // active and the temple opened.
    Fake part = after;
    const Request& firstRow = p.requests[0];
    part.rows[firstRow.word].row = kRowNone;
    SetMission(&part, kMissions[7].id, kActive, kUnread);
    for (Row& r : part.rows) {
        if (r.id == kLeave_gp_storm[0].id && r.mission == kMissions[7].id) r.row = 1;
    }
    SetMission(&part, kTemple.id, kAvailable, kUnread);
    const Readback c = Verify(before.rows, part.rows, p.requests);
    Check("verify: two missed", c.missed.size() == 2);
    Check("verify: the row's line", !c.missed.empty() &&
                                         MissLine(c.missed[0]).find("did NOT take: row") == 0);
    bool storm = false;
    for (const Miss& m : c.missed) storm = storm || (m.request.kind == Kind::Mission && m.graph == kActive);
    Check("verify: the mission left Active", storm);
    Check("verify: the rules' row", c.unasked.size() == 1);
    Check("verify: the temple opened by a rule",
            c.unaskedMissions.size() == 1 && c.unaskedMissions[0].mission == kTemple.id &&
                c.unaskedMissions[0].after == kAvailable);

    // The second look (StoryStampGame.cpp Settle): the plan made again on what the graph reads
    // after the stamp asks exactly what did not stick, and nothing of the temple.
    const Plan again = MakePlan(part.rows, true);
    bool row = false, mission = false, temple = false;
    for (const Request& q : again.requests) {
        row = row || (q.kind == Kind::Row && q.word == firstRow.word);
        mission = mission || (q.kind == Kind::Mission && q.id == kMissions[7].id);
        temple = temple || q.id == kTemple.id || q.mission == kTemple.id;
    }
    Check("second look: the refused row again", row);
    Check("second look: the mission left Active again", mission);
    Check("second look: not the temple", !temple);
    // The rolled-back story of bout 253: the missions after m_gp_occupation back to Unavailable
    // with their rows none: the second look asks them all again.
    Fake rolled = after;
    for (size_t m = 3; m < kMissionCount; ++m) {
        SetMission(&rolled, kMissions[m].id, kUnavailable, kRowNone);
    }
    const Plan back = MakePlan(rolled.rows, true);
    int missions = 0;
    for (const Request& q : back.requests) missions += q.kind == Kind::Mission;
    Check("second look: a rolled-back story is asked again", missions == static_cast<int>(kMissionCount) - 3);
}

void TestBackup() {
    Check("backup: the name", BackupName(2026, 12, 9, 15, 4, 1) == L"backup-20261209-150401");
    const std::wstring base = L"C:\\Game\\TsushimaVR Save\\";
    Check("backup: the folder keeps the id one level down",
          BackupFolder(base, base + L"76561198000000000\\", L"backup-20261209-150401") ==
              base + L"backup-20261209-150401\\76561198000000000\\");
    Check("backup: no trailing slash", BackupFolder(base, base + L"7656", L"b") == base + L"b\\7656\\");
    Check("backup: not under the base", BackupFolder(base, L"C:\\Other\\7656\\", L"b").empty());
    Check("backup: no player folder", BackupFolder(base, L"", L"b").empty());
    Check("backup: the base itself", BackupFolder(base, base, L"b").empty());
    Check("backup: two levels down refused", BackupFolder(base, base + L"a\\b\\", L"b").empty());
    Check("backup: no base", BackupFolder(L"", base + L"a\\", L"b").empty());
}

void TestShore() {
    Check("shore: the spawn", ShoreDistance(kShore) == 0.0f);
    const float cutscene[3] = {60431.0f, -266588.0f, -426.0f};
    const float d = ShoreDistance(cutscene);
    Check("shore: the cutscene's place is 1.8 m away", d > 170.0f && d < 190.0f);
}

}  // namespace

int main() {
    TestWords();
    TestGuard();
    TestPlan();
    TestVerify();
    TestBackup();
    TestShore();
    std::printf("story_stamp_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
