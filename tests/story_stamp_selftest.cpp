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

#include "game/IkiGate.h"
#include "game/StoryHide.h"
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
    // After the beach (StoryHide.h): on with the stamp unless keep_story / keep_exile.
    const auto shipped = Parse("stamp\n", true, &bad);
    Check("words: the shipped stamp hides the story", shipped.hideStory && shipped.exileOpen && bad == 0);
    Check("words: keep_story", !Parse("stamp keep_story", true, &bad).hideStory && bad == 0);
    Check("words: keep_story keeps the exile answer word apart",
          Parse("stamp keep_story", true, &bad).exileOpen);
    Check("words: keep_exile", !Parse("stamp keep_exile", true, &bad).exileOpen &&
                                   Parse("stamp keep_exile", true, &bad).hideStory && bad == 0);
    Check("words: hide_story after keep_story", Parse("keep_story hide_story stamp", true, &bad).hideStory);
    Check("words: exile after keep_exile", Parse("keep_exile exile stamp", true, &bad).exileOpen && bad == 0);
    // The act on the map card: on with the shipped stamp unless keep_act.
    Check("words: the shipped stamp hides the act", shipped.hideAct);
    Check("words: keep_act", !Parse("stamp keep_act", true, &bad).hideAct &&
                                 Parse("stamp keep_act", true, &bad).hideStory && bad == 0);
    Check("words: hide_act after keep_act", Parse("keep_act hide_act stamp", true, &bad).hideAct && bad == 0);
}

// The act on the map card (StoryHide.h): the game's act text ids, our text, the words' match.
void TestActCard() {
    using tsv::storyhide::ActForm;
    using tsv::storyhide::ActTextByWords;
    using tsv::storyhide::ActTextFor;
    using tsv::storyhide::ActWordAt;
    using tsv::storyhide::FindActText;
    using tsv::storyhide::kActTextCount;
    using tsv::storyhide::kActTexts;
    using tsv::storyhide::OurActText;
    using tsv::storyhide::WarCount;
    // The ids: twelve, none twice; "Act III" and "Act 3: ..." among them.
    Check("act: twelve ids", kActTextCount == 12);
    std::set<uint64_t> ids;
    for (const auto& a : kActTexts) ids.insert(a.tbid);
    Check("act: no id twice", ids.size() == kActTextCount);
    Check("act: Act III bare", FindActText(0xC3145DE58193F760ull) &&
                                   FindActText(0xC3145DE58193F760ull)->form == ActForm::Bare);
    Check("act: Act 3 titled", FindActText(0x384FAC3F863ACB44ull) &&
                                   FindActText(0x384FAC3F863ACB44ull)->form == ActForm::Titled);
    Check("act: two lines", FindActText(0xAFC0F74B6D2EEC8Bull) &&
                                FindActText(0xAFC0F74B6D2EEC8Bull)->form == ActForm::TwoLines);
    Check("act: the Map tab is not an act", !FindActText(0x493A7ABD1845E903ull));
    Check("act: no id (-1)", !FindActText(~0ull));
    // Our text, with and without the war's count.
    const WarCount none{};
    const WarCount some{3, 40};
    Check("ours: bare, no book", OurActText(ActForm::Bare, none) == "Tsushima");
    Check("ours: bare, the count", OurActText(ActForm::Bare, some) == "Tsushima: 3 of 40 freed");
    Check("ours: titled", OurActText(ActForm::Titled, some) == "Retake Tsushima: 3 of 40 freed");
    Check("ours: two lines", OurActText(ActForm::TwoLines, some) == "Retake Tsushima\n3 of 40 freed");
    Check("ours: titled, no book", OurActText(ActForm::Titled, none) == "Retake Tsushima");
    Check("ours: held above the total is the total", OurActText(ActForm::Bare, WarCount{50, 40}) ==
                                                         "Tsushima: 40 of 40 freed");
    Check("ours: held below 0 is 0", OurActText(ActForm::Bare, WarCount{-2, 40}) == "Tsushima: 0 of 40 freed");
    for (const auto& a : kActTexts) {
        const std::string t = OurActText(a.form, some);
        Check("ours: never the word Act", t.find("Act") == std::string::npos);
        Check("ours: no he or Jin", t.find("Jin") == std::string::npos && t.find(" he ") == std::string::npos);
    }
    // The words.
    Check("word: Act III", ActWordAt("Act III", 0) == 7);
    Check("word: Act IV", ActWordAt("Act IV", 0) == 6);
    Check("word: Act 3:", ActWordAt("Act 3: x", 0) == 5);
    Check("word: ACT II", ActWordAt("ACT II", 0) == 6);
    Check("word: not Actor", ActWordAt("Actor 3", 0) == 0);
    Check("word: not Class Act", ActWordAt("Class Act", 6) == 0);
    Check("word: not Act now", ActWordAt("Act now", 0) == 0);
    Check("word: not Act 12", ActWordAt("Act 12", 0) == 0);
    Check("word: not Act IIx", ActWordAt("Act IIx", 0) == 0);
    Check("word: not mid-word", ActWordAt("xAct 3", 1) == 0);
    Check("word: Act with no number", ActWordAt("Act", 0) == 0 && ActWordAt("Act ", 0) == 0);
    std::string out;
    Check("by words: Act 3", ActTextByWords("Act 3", some, &out) && out == "Tsushima: 3 of 40 freed");
    Check("by words: Act III: ...", ActTextByWords("Act III: Something", some, &out) &&
                                        out == "Retake Tsushima: 3 of 40 freed");
    Check("by words: Act 1 newline ...", ActTextByWords("Act 1\nSomething", some, &out) &&
                                             out == "Retake Tsushima\n3 of 40 freed");
    Check("by words: inside a label", ActTextByWords("Kamiagata - Act III", some, &out) && out == "Kamiagata");
    Check("by words: inside, two lines", ActTextByWords("Kamiagata\nAct III", some, &out) && out == "Kamiagata");
    Check("by words: lead, more words", ActTextByWords("Act III Complete", some, &out) && out == "Complete");
    Check("by words: Class Act is kept", !ActTextByWords("Class Act", some, &out));
    Check("by words: no act", !ActTextByWords("Track Location", some, &out));
    Check("by words: empty", !ActTextByWords("", some, &out));
    // By id first (any language's text), then by words.
    const tsv::storyhide::ActText* byId = nullptr;
    Check("for: by id, any text", ActTextFor(0xC3145DE58193F760ull, "III. Akt", some, &out, &byId) && byId &&
                                      out == "Tsushima: 3 of 40 freed");
    Check("for: by id, no text read", ActTextFor(0x384FAC3F863ACB44ull, "", none, &out) && out == "Retake Tsushima");
    Check("for: by words, unknown id", ActTextFor(0x1234ull, "Act II", some, &out, &byId) && !byId);
    Check("for: neither", !ActTextFor(0x1234ull, "Map", some, &out));
}

// After the beach (StoryHide.h): the story list, the flags, the followed tale, what is open, why not.
void TestHide() {
    using tsv::storyhide::DecideFollow;
    using tsv::storyhide::Follow;
    using tsv::storyhide::Hidden;
    using tsv::storyhide::Inputs;
    using tsv::storyhide::IsHidden;
    using tsv::storyhide::IsStory;
    using tsv::storyhide::kActive;
    using tsv::storyhide::kAvailable;
    using tsv::storyhide::kComplete;
    using tsv::storyhide::kStorm;
    using tsv::storyhide::kStory;
    using tsv::storyhide::kStoryCount;
    using tsv::storyhide::MayPutBack;
    using tsv::storyhide::Mission;
    using tsv::storyhide::NewlyOpen;
    using tsv::storyhide::OpenText;
    using tsv::storyhide::PastPrologue;
    using tsv::storyhide::StoryIndex;
    using tsv::storyhide::WantsBackup;
    using tsv::storyhide::WhyNot;
    // The list: 51 missions, no id twice, every name m_gp_*; the prologue's and Iki's gate missions in it.
    Check("hide: 51 story missions", kStoryCount == 51);
    bool unique = true, named = true;
    for (size_t i = 0; i < kStoryCount; ++i) {
        named = named && std::string(kStory[i].name).rfind("m_gp_", 0) == 0;
        for (size_t j = i + 1; j < kStoryCount; ++j) unique = unique && kStory[i].id != kStory[j].id;
    }
    Check("hide: no id twice", unique);
    Check("hide: every one is m_gp_*", named);
    bool prologue = true;
    for (size_t m = 0; m + 1 < kMissionCount; ++m) prologue = prologue && IsStory(kMissions[m].id);  // not the systemics switch
    Check("hide: the eight prologue missions are story", prologue);
    Check("hide: the systemics switch is not story", !IsStory(kMissions[kMissionCount - 1].id));
    Check("hide: the temple is not story", !IsStory(kTemple.id));
    int ikiMissions = 0;
    for (const auto& g : tsv::ikigate::kGate) {
        if (std::string(g.name).rfind("m_gp_", 0) == 0) {
            ++ikiMissions;
            Check("hide: Iki's gate missions are story", IsStory(g.id));
        }
    }
    Check("hide: Iki's gate has its three story missions", ikiMissions == 3);
    Check("hide: m_gp_storm is the prologue's end", StoryIndex(kStorm) >= 0 &&
                                                        std::string(kStory[StoryIndex(kStorm)].name) == "m_gp_storm");
    Check("hide: m_gp_pass (the exile's next) is story", IsStory(0x1085E523DC17C299ull));
    Check("hide: m_gp_exile is story", IsStory(0x84D36725928D9A45ull));
    Check("hide: a loose task is not story", !IsStory(kLoose[0].id));
    Check("hide: 0 is not story", !IsStory(0));

    // The flags: our five bits in, the game's others kept; put back only over our own byte.
    Check("hide: flags 0 -> 0x1F", Hidden(0) == 0x1F);
    Check("hide: the game's 0x40 kept", Hidden(0x40) == 0x5F);
    Check("hide: 0x1F reads hidden", IsHidden(0x1F) && IsHidden(0xFF));
    Check("hide: 0x08 alone is not hidden", !IsHidden(0x08));
    Check("hide: put back over our byte", MayPutBack(0x5F, 0x5F));
    Check("hide: the game wrote since: left", !MayPutBack(0x40, 0x5F));

    // The followed tale.
    Check("follow: off passes", DecideFollow(false, true, true) == Follow::Pass);
    Check("follow: a tale of ours passes", DecideFollow(true, false, true) == Follow::Pass);
    Check("follow: the game's unfollow passes", DecideFollow(true, false, false) == Follow::Pass);
    Check("follow: a story mission refused", DecideFollow(true, true, false) == Follow::Refuse);
    Check("follow: a story mission over a story mission: let go",
          DecideFollow(true, true, true) == Follow::Unfollow);

    // What is open (the owner's save after the camps: story_tasks_199).
    const uint64_t pass = 0x1085E523DC17C299ull, eagle = 0x5E56CF798AF9AECCull, exile = 0x84D36725928D9A45ull;
    std::vector<Mission> before = {{kStorm, kComplete}, {exile, kComplete}, {pass, 0}, {eagle, 0}, {0x1234, kAvailable}};
    std::vector<Mission> now = {{kStorm, kComplete}, {exile, kComplete}, {pass, kAvailable}, {eagle, kActive},
                                {0x1234, kAvailable}};
    Check("open: none before", OpenText(before).empty());
    Check("open: pass and eagle", OpenText(now) == "m_gp_iki_eagle Active, m_gp_pass Available" ||
                                      OpenText(now) == "m_gp_pass Available, m_gp_iki_eagle Active");
    Check("open: newly open names both", NewlyOpen(before, now) == OpenText(now));
    Check("open: nothing new the second time", NewlyOpen(now, now).empty());
    std::vector<Mission> later = now;
    later[2].state = kActive;  // m_gp_pass started
    Check("open: Available -> Active is new", NewlyOpen(now, later) == "m_gp_pass Active");
    Check("open: past the prologue", PastPrologue(now));
    std::vector<Mission> ride = {{kStorm, 0}, {kMissions[kInvasion].id, kActive}};
    Check("open: the beach ride is not past", !PastPrologue(ride));
    Check("open: no storm read is not past", !PastPrologue({}));

    // Why not.
    Inputs in;
    in.on = in.gate = in.graph = in.past = true;
    in.backup = 1;
    Check("why: all hold", std::string(WhyNot(in)).empty());
    Check("why: all hold: no backup wanted", !WantsBackup(in));
    Inputs b = in;
    b.backup = 0;
    Check("why: the backup first", !std::string(WhyNot(b)).empty() && WantsBackup(b));
    b.backup = -1;
    Check("why: a failed backup stops it", !std::string(WhyNot(b)).empty() && !WantsBackup(b));
    Inputs t = in;
    t.title = true;
    Check("why: the title", !std::string(WhyNot(t)).empty());
    Inputs h = in;
    h.stampHolds = true;
    h.backup = 0;
    Check("why: the spirit start runs: no hide, no backup yet", !std::string(WhyNot(h)).empty() && !WantsBackup(h));
    Inputs p = in;
    p.past = false;
    p.backup = 0;
    Check("why: the prologue: no hide, no backup", !std::string(WhyNot(p)).empty() && !WantsBackup(p));
    Inputs g = in;
    g.gate = false;
    Check("why: the game's own save folder", !std::string(WhyNot(g)).empty());
    Inputs o = in;
    o.on = false;
    Check("why: keep_story", !std::string(WhyNot(o)).empty());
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
    TestHide();
    TestActCard();
    std::printf("story_stamp_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
