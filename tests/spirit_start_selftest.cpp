// Offline checks for the spirit start (src/game/SpiritStart.h, docs/STORY-STAMP.md "Spirit
// start"): story.txt's at_grant / at_start, the at-grant guard (the beach under way passes), the
// trigger (the dismount; the grant and the beach's end as fallbacks; a held-A skip to the ride's
// own rows; not the ridge's skip, not a whole-graph change), the sequence (watch, fade out,
// stamp, place, the grown-Jin check, the second stamp, fade in) with its timeouts, the failures
// that fade back in at once, the title, noshore, and the summary line with each step's time.
//
//   build\bin\spirit_start_selftest.exe

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "game/GameFade.h"
#include "game/GamePause.h"
#include "game/IkiGate.h"
#include "game/SpiritStart.h"
#include "game/StoryProbe.h"
#include "game/StoryStamp.h"

using namespace tsv::spiritstart;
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

bool Has(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }

void TestWords() {
    using tsv::storyprobe::Parse;
    int bad = -1;
    Check("words: at_grant is the default", Parse("stamp", true, &bad).atGrant && bad == 0);
    Check("words: at_start", !Parse("stamp at_start", true, &bad).atGrant && bad == 0);
    Check("words: at_grant", Parse("stamp at_grant", true, &bad).atGrant && bad == 0);
    Check("words: the last wins", Parse("at_grant at_start", true, &bad).atGrant == false);
    Check("words: AT_GRANT any case", Parse("AT_START At_Grant", true, &bad).atGrant && bad == 0);
    Check("words: at_grant alone is not the stamp", !Parse("at_grant", true, &bad).stamp);
    Check("words: no file", Parse("", false, &bad).atGrant && !Parse("", false, &bad).stamp);
}

// A graph shaped as a new game's (as story_stamp_selftest's), m_gp_invasion with `done` rows
// complete.
std::vector<Row> Graph(int done) {
    std::vector<Row> rows;
    uint64_t next = 0x1000;
    auto add = [&](uint64_t id, uint64_t mission, int32_t graph, int32_t row) {
        Row r;
        r.word = static_cast<uint32_t>(rows.size());
        r.id = id;
        r.mission = mission;
        r.slot = mission ? 300 : -1;
        r.graph = graph;
        r.row = row;
        rows.push_back(r);
    };
    add(kStoneStance.id, 0, kUnread, kRowComplete);
    for (size_t m = 0; m < kMissionCount; ++m) {
        const MissionPlan& p = kMissions[m];
        for (int i = 0; i < p.rows; ++i) {
            add(next++, p.id, m == kInvasion ? kActive : kUnavailable,
                m == kInvasion && i < done ? kRowComplete : kRowNone);
        }
    }
    for (int i = 0; i < 11; ++i) add(next++, kTemple.id, kUnavailable, kRowNone);
    for (const Named& n : kLoose) add(n.id, 0, kUnread, kRowNone);
    for (const Named& n : kGrantMarkers) add(n.id, 0, kUnread, kRowNone);
    return rows;
}

void TestGuard() {
    Check("guard: just started passes both", Guard(Graph(2)).newGame && Guard(Graph(2), true).newGame);
    Check("guard: the ride (20 rows) fails the old guard", !Guard(Graph(20)).newGame);
    Check("guard: the ride passes the at-grant guard", Guard(Graph(20), true).newGame);
    Check("guard: its reading says prologue", Has(Guard(Graph(20), true).why, "prologue"));
    std::vector<Row> played = Graph(20);
    for (Row& r : played) {
        if (r.mission == kMissions[kInvasion].id) r.graph = kComplete;
    }
    Check("guard: m_gp_invasion complete fails the at-grant guard", !Guard(played, true).newGame);
    std::vector<Row> open = Graph(20);
    for (Row& r : open) {
        if (r.id == kLoose[kOpenWorldStart].id) r.row = kRowComplete;
    }
    Check("guard: the open world entered fails the at-grant guard", !Guard(open, true).newGame);
}

void TestMarkers() {
    std::vector<Row> rows = Graph(20);
    Check("markers: none before the grant", GrantMarker(rows) == nullptr);
    for (Row& r : rows) {
        if (r.id == kGrantMarkers[0].id) r.row = 1;  // active is not the grant
    }
    Check("markers: active is not complete", GrantMarker(rows) == nullptr);
    for (Row& r : rows) {
        if (r.id == kGrantMarkers[1].id) r.row = kRowComplete;
    }
    const char* m = GrantMarker(rows);
    Check("markers: the bonus set's armour", m && std::strcmp(m, "t_adachi_armor") == 0);
    for (Row& r : rows) {
        if (r.id == kGrantMarkers[0].id) r.row = kRowComplete;
    }
    m = GrantMarker(rows);
    Check("markers: the Traveler's Attire", m && std::strcmp(m, "guptask_traveler_upgrade_00") == 0);
    Check("markers: the list's ids are distinct", kGrantMarkers[0].id != kGrantMarkers[1].id);
}

// The invasion's row at `index` given the id `id` (Graph's rows are made-up ids).
void SetInvasionRow(std::vector<Row>* rows, int index, uint64_t id, int32_t row) {
    int i = 0;
    for (Row& r : *rows) {
        if (r.mission != kMissions[kInvasion].id) continue;
        if (i++ == index) {
            r.id = id;
            r.row = row;
            return;
        }
    }
}

void TestTrigger() {
    // The ridge's cutscenes skipped with held A (bout 253: 30 rows at once) up to the ride.
    std::vector<Row> rows = Graph(30);
    Check("trigger: the skipped ridge and the ride: none", FindTrigger(rows).trigger == Trigger::None);
    SetInvasionRow(&rows, 36, kDismountMarkers[0].id, kRowNone);
    Check("trigger: the dismount row not reached: none", FindTrigger(rows).trigger == Trigger::None);
    SetInvasionRow(&rows, 36, kDismountMarkers[0].id, kRowActive);
    Found f = FindTrigger(rows);
    Check("trigger: the dismount starts", f.trigger == Trigger::Dismount &&
                                              Has(f.why, "t_player_dismounted_animation_event"));
    SetInvasionRow(&rows, 36, kDismountMarkers[0].id, kRowNone);
    SetInvasionRow(&rows, 38, kDismountMarkers[1].id, kRowComplete);
    f = FindTrigger(rows);
    Check("trigger: a later marker (a pass missed the first)",
          f.trigger == Trigger::Dismount && Has(f.why, "t_player_knocked_out_black_fill"));
    // A marker's id outside m_gp_invasion is not the dismount.
    std::vector<Row> loose = Graph(30);
    for (Row& r : loose) {
        if (r.mission == 0 && r.id == kGrantMarkers[5].id) r.id = kDismountMarkers[0].id, r.row = kRowComplete;
    }
    Check("trigger: a loose row with the id is not the dismount", FindTrigger(loose).trigger == Trigger::None);
    // The grant's markers: a fallback while m_gp_invasion is Active.
    std::vector<Row> grant = Graph(30);
    for (Row& r : grant) {
        if (r.id == kGrantMarkers[0].id) r.row = kRowComplete;
    }
    f = FindTrigger(grant);
    Check("trigger: the grant as a fallback", f.trigger == Trigger::Grant && Has(f.why, "guptask_traveler_upgrade_00"));
    // Bout 253's whole-graph change: m_gp_invasion Complete with the grant's rows: not "the grant",
    // the beach's end (stamp now, loudly).
    for (Row& r : grant) {
        if (r.mission == kMissions[kInvasion].id) r.graph = kComplete;
    }
    f = FindTrigger(grant);
    Check("trigger: a whole-graph change is not the grant", f.trigger == Trigger::PastBeach && Has(f.why, "no longer Active"));
    Check("trigger: no graph: none", FindTrigger({}).trigger == Trigger::None);
}

// The skip trigger reads the ride's own rows (kRideMarkers), not a row count. m_gp_invasion's
// row 30 is word 2545, t_ride_through_cavalry_first_beachhead; row 31 t_REFORM_cavalry_on_beach;
// row 36 the dismount (word 2551). The owner's skip run (2026-12-09 17:45, story_probe_12): held-A
// skips 1 to 4 ended before the ride; skip 5 ended with the ride row active (214.2 s); MissionFail
// put it back to none (the checkpoint, 16 rows), and the replayed ride made it active again.
std::vector<Row> Ride(int done, int32_t rideRow, int32_t reformRow = kRowNone) {
    std::vector<Row> rows = Graph(done);
    SetInvasionRow(&rows, 30, kRideMarkers[0].id, rideRow);
    SetInvasionRow(&rows, 31, kRideMarkers[1].id, reformRow);
    return rows;
}

// A dismount of the player's own during the ride (the owner, 2026-12-11): SaddleWatch, then
// FindTrigger's OwnDismount.
void TestOwnDismount() {
    SaddleWatch w;
    // Before the ride (the camp, the ridge): riding and on foot count for nothing.
    Check("own: before the ride, in the saddle: nothing", !w.Update(1, false, 1000));
    Check("own: before the ride, on foot for long: nothing", !w.Update(0, false, 5000) && !w.rode());
    // The ride begun but never seen in the saddle (a pass that missed it): no trigger.
    Check("own: the ride, on foot, never seen riding: nothing", !w.Update(0, true, 6000) && !w.Update(0, true, 9000));
    // In the saddle, then off.
    Check("own: the ride in the saddle: nothing yet", !w.Update(1, true, 10000) && w.rode());
    Check("own: off the horse at once: not yet", !w.Update(0, true, 10100));
    Check("own: an unread pass neither counts nor breaks", !w.Update(-1, true, 10500));
    Check("own: off under the settle: not yet", !w.Update(0, true, 10100 + kOwnDismountSettleMs - 1));
    Check("own: off for the settle: the trigger", w.Update(0, true, 10100 + kOwnDismountSettleMs));
    // Back in the saddle before the settle (a bump, a cutscene's mount): starts over.
    SaddleWatch b;
    b.Update(1, true, 1000);
    b.Update(0, true, 1100);
    b.Update(1, true, 1500);
    Check("own: back in the saddle starts over", !b.Update(0, true, 1600) && !b.Update(0, true, 1600 + kOwnDismountSettleMs - 1) &&
                                                     b.Update(0, true, 1600 + kOwnDismountSettleMs));
    // A checkpoint puts the ride's rows back: forgotten until the ride and the saddle again.
    SaddleWatch c;
    c.Update(1, true, 1000);
    c.Update(0, false, 1100);
    Check("own: the ride's rows went back: forgotten", !c.rode() && !c.Update(0, true, 5000));
    c.Reset();
    Check("own: reset", !c.rode());

    // FindTrigger: the ride begun (its row active or complete) and the watch's word.
    Found f = FindTrigger(Ride(30, kRowActive), false, true);
    Check("own: the ride active and off the horse: the trigger",
          f.trigger == Trigger::OwnDismount && Has(f.why, "off the horse") &&
              Has(f.why, "t_ride_through_cavalry_first_beachhead"));
    f = FindTrigger(Ride(31, kRowComplete, kRowActive), false, true);
    Check("own: later in the charge: the trigger", f.trigger == Trigger::OwnDismount);
    Check("own: the ride not begun: none (the camp's own dismounts)",
          FindTrigger(Ride(16, kRowNone), false, true).trigger == Trigger::None);
    Check("own: not said: none (the dismount waited for)",
          FindTrigger(Ride(30, kRowActive), false, false).trigger == Trigger::None);
    // The game's own dismount names itself first.
    std::vector<Row> rows = Ride(36, kRowComplete, kRowComplete);
    SetInvasionRow(&rows, 36, kDismountMarkers[0].id, kRowActive);
    Check("own: the archer's shot first", FindTrigger(rows, false, true).trigger == Trigger::Dismount);
    // Before a skip's: the player's own dismount is what happened.
    Check("own: before the skip's word", FindTrigger(Ride(30, kRowActive), true, true).trigger == Trigger::OwnDismount);
    // The sequence starts the black on it as on the dismount.
    Sequence seq;
    Seen s;
    s.now = 1000;
    s.armed = true;
    s.trigger = true;
    const Act a = seq.Update(s);
    Check("own: the sequence fades to black", a.fadeOut && seq.step() == Step::FadeOut);
}

void TestSkipTrigger() {
    // A skip before the ride: the ride row none, whatever the count.
    Check("skip: an early cutscene skipped (5 rows): none", FindTrigger(Ride(5, kRowNone), true).trigger == Trigger::None);
    Check("skip: skip 4's end (13 rows): none", FindTrigger(Ride(13, kRowNone), true).trigger == Trigger::None);
    Check("skip: the ridge skipped, ride row not yet active (30 rows): none",
          FindTrigger(Ride(30, kRowNone), true).trigger == Trigger::None);
    Check("skip: bout 261's 28 rows alone no longer count", FindTrigger(Graph(28), true).trigger == Trigger::None);
    Check("skip: the checkpoint's 16 rows, ride row reset: none",
          FindTrigger(Ride(16, kRowNone), true).trigger == Trigger::None);
    // A skip that lands at the ride: the ride row active.
    Found f = FindTrigger(Ride(30, kRowActive), true);
    Check("skip: the ride row active after a skip: the trigger",
          f.trigger == Trigger::Skip && Has(f.why, "skipped") && Has(f.why, "t_ride_through_cavalry_first_beachhead") &&
              Has(f.why, "30 rows"));
    Check("skip: the ride row active with few rows counted: still the trigger",
          FindTrigger(Ride(16, kRowActive), true).trigger == Trigger::Skip);
    // A skip during the ride: the ride row complete, the charge's next row active.
    f = FindTrigger(Ride(31, kRowComplete, kRowActive), true);
    Check("skip: during the ride (the ride complete, the reform active): the trigger",
          f.trigger == Trigger::Skip && Has(f.why, "t_ride_through_cavalry_first_beachhead"));
    f = FindTrigger(Ride(30, kRowNone, kRowActive), true);
    Check("skip: a later ride row alone (a pass missed the first): the trigger",
          f.trigger == Trigger::Skip && Has(f.why, "t_REFORM_cavalry_on_beach"));
    // No skip: the ride is played, the dismount is waited for.
    Check("skip: the ride played, no skip: none (the dismount waited for)",
          FindTrigger(Ride(30, kRowActive), false).trigger == Trigger::None);
    Check("skip: during the ride, no skip: none",
          FindTrigger(Ride(31, kRowComplete, kRowActive), false).trigger == Trigger::None);
    Check("skip: nothing at all: none", FindTrigger(Graph(5), false).trigger == Trigger::None);
    // A skip after the dismount already happened: the dismount names itself.
    std::vector<Row> rows = Ride(36, kRowComplete, kRowComplete);
    SetInvasionRow(&rows, 36, kDismountMarkers[0].id, kRowComplete);
    f = FindTrigger(rows, true);
    Check("skip: after the dismount: the dismount first", f.trigger == Trigger::Dismount);
    SetInvasionRow(&rows, 36, kDismountMarkers[0].id, kRowActive);
    Check("skip: at the dismount: the dismount first", FindTrigger(rows, true).trigger == Trigger::Dismount);
    // A ride id outside m_gp_invasion is not the ride.
    std::vector<Row> loose = Graph(30);
    for (Row& r : loose) {
        if (r.mission == 0 && r.id == kGrantMarkers[5].id) r.id = kRideMarkers[0].id, r.row = kRowActive;
    }
    Check("skip: a loose row with the ride's id is not the ride", FindTrigger(loose, true).trigger == Trigger::None);
    Check("skip: no graph: none", FindTrigger({}, true).trigger == Trigger::None);
    // m_gp_invasion done (the whole intro skipped): the beach's end, as before.
    std::vector<Row> past = Ride(30, kRowComplete);
    for (Row& r : past) {
        if (r.mission == kMissions[kInvasion].id) r.graph = kComplete;
    }
    Check("skip: m_gp_invasion complete: past the beach", FindTrigger(past, true).trigger == Trigger::PastBeach);
    Check("skip: m_gp_invasion complete, no skip: past the beach", FindTrigger(past, false).trigger == Trigger::PastBeach);
    // The markers' ids are distinct from each other and from the dismount's.
    bool distinct = true;
    for (size_t i = 0; i < sizeof(kRideMarkers) / sizeof(kRideMarkers[0]); ++i) {
        for (size_t j = i + 1; j < sizeof(kRideMarkers) / sizeof(kRideMarkers[0]); ++j) {
            if (kRideMarkers[i].id == kRideMarkers[j].id) distinct = false;
        }
        for (const Named& d : kDismountMarkers) {
            if (d.id == kRideMarkers[i].id) distinct = false;
        }
    }
    Check("skip: the ride markers are distinct", distinct);
    // The at-grant guard still holds at the ride (the stamp's guard after a skip).
    Check("skip: the at-grant guard holds at the ride rows", Guard(Ride(30, kRowActive), true).newGame);
}

// The game side, as a test drives it.
struct Run {
    Sequence q;
    Seen s;
    int fadeOuts = 0, stamps = 0, places = 0, fadeIns = 0, summaries = 0, loud = 0, letGos = 0;
    int dismounts = 0, withMount = 0, pauseLetGos = 0;
    Act last;

    Run() {
        s.now = 10000;
        s.armed = true;
    }
    Act Pass(uint64_t ms = 500) {
        s.now += ms;
        last = q.Update(s);
        fadeOuts += last.fadeOut;
        stamps += last.stamp;
        places += last.place;
        fadeIns += last.fadeIn;
        summaries += last.summary;
        loud += last.loud;
        letGos += last.letGoGameBlack;
        dismounts += last.dismount;
        withMount += last.place && last.placeWithMount;
        pauseLetGos += last.letGoPauses;
        return last;
    }
    // Passes until the step changes (at most `most`).
    void Until(Step step, int most = 1000) {
        for (int i = 0; i < most && q.step() != step; ++i) Pass();
    }
};

void TestHappy() {
    Run r;
    r.Pass();
    Check("happy: armed, no grant: watching", r.q.step() == Step::Watch && r.fadeOuts == 0);
    r.s.armed = false;
    r.s.trigger = true;
    r.Pass();
    Check("happy: a grant while not armed does nothing", r.q.step() == Step::Watch);
    r.s.armed = true;
    const Act a = r.Pass();
    Check("happy: the grant fades out", a.fadeOut && r.q.step() == Step::FadeOut && a.why);
    Check("happy: black", r.q.black());
    r.Pass(500);
    Check("happy: not stamped before black", r.stamps == 0);
    r.Until(Step::Stamp);
    Check("happy: stamped once black", r.stamps == 1 && r.q.step() == Step::Stamp);
    r.Pass();
    Check("happy: waits for the stamp", r.q.step() == Step::Stamp && r.places == 0);
    r.s.stampEnded = true;
    r.s.stampTook = 120;
    r.s.stampAsked = 124;
    r.Pass();
    Check("happy: the stamp ended: Jin moved", r.places == 1 && r.q.step() == Step::Place);
    r.Pass();
    Check("happy: waits for the place", r.q.step() == Step::Place && r.fadeIns == 0);
    r.s.placeEnded = true;
    r.s.placeDone = true;
    r.s.placeGround = true;
    r.Pass();
    Check("happy: placed: watching he stays, still black",
          r.q.step() == Step::Stay && r.fadeIns == 0 && r.q.black() && r.last.why && Has(r.last.why, "stays there"));
    const uint64_t stayAt = r.s.now;
    r.Until(Step::FadeIn);
    Check("happy: stayed: fades in", r.fadeIns == 1 && r.q.step() == Step::FadeIn && !r.q.failed());
    Check("happy: stayed his time first", r.s.now - stayAt >= kStayMs);
    Check("happy: the stay is said", r.last.why && Has(r.last.why, "stayed on the shore"));
    Check("happy: nothing placed again, no game black", r.places == 1 && r.letGos == 0 && r.q.replaces() == 0);
    Check("happy: no longer black", !r.q.black());
    r.Until(Step::Done);
    Check("happy: done, one summary", r.summaries == 1 && r.q.step() == Step::Done);
    Check("happy: nothing loud", r.loud == 0);
    Check("happy: the counts kept", r.q.took() == 120 && r.q.asked() == 124 && r.q.placed() && r.q.ground());
    r.Pass();
    r.Pass();
    Check("happy: done stays done", r.q.step() == Step::Done && r.fadeOuts == 1 && r.fadeIns == 1);
    const float shore[3] = {kShore[0], kShore[1] + 500.0f, kShore[2]};
    const std::string line = r.q.Summary(r.s.now, shore);
    Check("happy: summary head", Has(line, "spirit start: done in "));
    Check("happy: summary stamp", Has(line, "stamp 120 of 124 took"));
    Check("happy: summary Jin", Has(line, "Jin at (60334, -266242, -453), 5 m from the shore"));
    Check("happy: summary no failure", !Has(line, "FAILED"));
    Check("happy: summary steps", Has(line, ", stay ") && Has(line, "fade in 3.0 s") && !Has(line, "placed again"));
    Check("happy: summary unread place", Has(r.q.Summary(r.s.now, nullptr), "Jin's place did not read"));
    r.q.Reset();
    Check("happy: reset watches again", r.q.step() == Step::Watch && r.q.took() == 0);
}

void TestAdult() {
    {
        // Young Jin under the black (bout 253): no fade-in; stamped again after kAdultRetryMs and
        // moved again; then the grown Jin: fade in.
        Run r;
        r.s.trigger = true;
        r.Pass();
        r.Until(Step::Stamp);
        r.s.stampEnded = true;
        r.s.stampTook = 20;
        r.s.stampAsked = 39;
        r.Pass();
        r.s.heroJoints = 634;
        r.s.placeEnded = true;
        r.s.placeDone = true;
        r.s.placeGround = true;
        r.Pass();
        r.Until(Step::Adult);
        Check("adult: young Jin: still black", r.q.step() == Step::Adult && r.fadeIns == 0 && r.q.black());
        Check("adult: young Jin: said", r.last.why && Has(r.last.why, "NOT the grown Jin (634 joints"));
        const uint64_t at = r.s.now;
        int restamps = 0;
        while (r.q.step() == Step::Adult && r.s.now - at < kAdultRetryMs + 2000) restamps += r.Pass().restamp;
        Check("adult: stamped again after its time", restamps == 1 && r.q.step() == Step::Restamp &&
                                                        r.s.now - at >= kAdultRetryMs);
        Check("adult: the second stamp is said, not a failure yet",
              r.loud == 0 && r.last.why && Has(r.last.why, "stamping again"));
        r.s.placeEnded = false;
        r.Pass();
        Check("adult: waits for the second stamp", r.q.step() == Step::Restamp && r.places == 1);
        r.s.restampEnded = true;
        r.Pass();
        Check("adult: moved again", r.q.step() == Step::Place && r.places == 2);
        r.s.placeEnded = true;
        r.s.heroJoints = kGrownJoints;
        r.Pass();
        Check("adult: moved again: watched again", r.q.step() == Step::Stay);
        r.Until(Step::FadeIn);
        Check("adult: the grown Jin: fades in", r.q.step() == Step::FadeIn && r.fadeIns == 1 && !r.q.failed());
        r.Until(Step::Done);
        const std::string line = r.q.Summary(r.s.now, nullptr);
        Check("adult: summary: the grown Jin", Has(line, "the grown Jin (655 joints)") && Has(line, "stamped twice"));
        Check("adult: summary: the steps' times", Has(line, "fade out 1.") && Has(line, "stamp again") &&
                                                      Has(line, ", check ") && Has(line, "fade in 3.0 s"));
    }
    {
        // Never the grown Jin: one second stamp, then fade in anyway, loudly.
        Run r;
        r.s.trigger = true;
        r.s.heroJoints = 634;
        r.Pass();
        r.Until(Step::Stamp);
        r.s.stampEnded = true;
        r.s.stampTook = 1;
        r.s.stampAsked = 1;
        r.s.restampEnded = true;
        r.s.placeEnded = true;
        r.s.placeDone = true;
        r.Until(Step::FadeIn, 400);
        Check("adult: never grown: faded in, loud", r.q.step() == Step::FadeIn && r.q.failed() &&
                                                       Has(r.q.failure(), "still NOT the grown Jin"));
        Check("adult: never grown: one second stamp only", r.q.restamped());
        Check("adult: never grown: within the whole cap", r.s.now - r.q.startedAt() <= kMostBlackMs + 500);
        r.Until(Step::Done);
        Check("adult: never grown: summary", Has(r.q.Summary(r.s.now, nullptr), "NOT the grown Jin (634 joints)"));
    }
    {
        // His skeleton not seen (a menu?): not the grown Jin either.
        Run r;
        r.s.trigger = true;
        r.s.heroSeen = false;
        r.s.shore = false;
        r.Pass();
        r.Until(Step::Stamp);
        r.s.stampEnded = true;
        r.s.stampTook = 1;
        r.s.stampAsked = 1;
        r.Pass();
        Check("adult: unseen: noshore waits too", r.q.step() == Step::Adult && r.places == 0 && r.fadeIns == 0);
        r.s.heroSeen = true;
        r.Pass();
        Check("adult: seen grown: fades in", r.q.step() == Step::FadeIn && !r.q.failed() && r.q.grown());
    }
}

void TestTimeouts() {
    {
        Run r;
        r.s.trigger = true;
        r.Pass();
        r.Until(Step::Stamp);
        const uint64_t at = r.s.now;
        while (r.q.step() == Step::Stamp && r.s.now - at < kStampMostMs + 2000) r.Pass();
        Check("timeout: the stamp: faded in", r.q.step() == Step::FadeIn && r.fadeIns == 1);
        Check("timeout: the stamp: loud, Jin not moved", r.loud == 1 && r.places == 0 && r.q.failed());
        Check("timeout: the stamp: not before its time", r.s.now - at > kStampMostMs);
        r.Until(Step::Done);
        Check("timeout: the stamp: the summary says so",
              r.summaries == 1 && Has(r.q.Summary(r.s.now, nullptr), "ENDED EARLY") &&
                  Has(r.q.Summary(r.s.now, nullptr), "FAILED: the stamp did not finish"));
    }
    {
        Run r;
        r.s.trigger = true;
        r.Pass();
        r.Until(Step::Stamp);
        r.s.stampEnded = true;
        r.s.stampTook = 5;
        r.s.stampAsked = 5;
        r.Pass();
        const uint64_t at = r.s.now;
        r.Until(Step::FadeIn);
        Check("timeout: the place: faded in, loud", r.fadeIns == 1 && r.loud == 1);
        Check("timeout: the place: after its time", r.s.now - at > kPlaceMostMs);
        Check("timeout: the place: before the whole cap", r.s.now - r.q.startedAt() < kMostBlackMs);
    }
    {
        // The whole black's cap: a stamp that ends just before its own timeout, then a place
        // that never ends, runs into the cap first.
        Run r;
        r.s.trigger = true;
        r.Pass();
        r.Until(Step::Stamp);
        r.s.now += kStampMostMs - 1000;
        r.s.stampEnded = true;
        r.s.stampTook = 1;
        r.s.stampAsked = 1;
        r.Pass();
        Check("cap: placing", r.q.step() == Step::Place);
        r.Until(Step::FadeIn);
        Check("cap: faded in by the whole cap or the place's", r.fadeIns == 1 && r.loud == 1);
        Check("cap: within the cap", r.s.now - r.q.startedAt() <= kMostBlackMs + 500);
    }
}

void TestFailures() {
    {
        Run r;
        r.s.trigger = true;
        r.Pass();
        r.Until(Step::Stamp);
        r.s.stampEnded = true;  // took nothing
        r.Pass();
        Check("fail: nothing taken: fades in at once, Jin not moved",
              r.fadeIns == 1 && r.places == 0 && r.loud == 1 && r.q.step() == Step::FadeIn);
    }
    {
        Run r;
        r.s.trigger = true;
        r.Pass();
        r.Until(Step::Stamp);
        r.s.stampEnded = true;
        r.s.stampTook = 3;
        r.s.stampAsked = 3;
        r.Pass();
        r.s.placeEnded = true;  // placeDone false
        r.Pass();
        Check("fail: the place failed: fades in, loud", r.fadeIns == 1 && r.loud == 1 && r.q.failed());
        Check("fail: the place failed: in the summary", Has(r.q.Summary(r.s.now, nullptr), "placing Jin FAILED"));
    }
    {
        Run r;
        r.s.trigger = true;
        r.Pass();
        r.Until(Step::Stamp);
        r.s.stampEnded = true;
        r.s.stampTook = 3;
        r.s.stampAsked = 3;
        r.Pass();
        r.s.placeEnded = true;
        r.s.placeDone = true;  // no ground
        r.Until(Step::FadeIn);
        Check("no ground: fades in, not a failure", r.fadeIns == 1 && r.loud == 0 && !r.q.failed() && !r.q.ground());
    }
    {
        Run r;
        r.s.trigger = true;
        r.s.shore = false;
        r.Pass();
        r.Until(Step::Stamp);
        r.s.stampEnded = true;
        r.s.stampTook = 3;
        r.s.stampAsked = 4;
        r.Pass();
        Check("noshore: fades in, Jin stays, not loud", r.fadeIns == 1 && r.places == 0 && r.loud == 0);
    }
    {
        Run r;
        r.s.trigger = true;
        r.Pass();
        r.Pass();
        r.s.title = true;
        r.Pass();
        Check("title: mid fade-out: fades in, loud", r.fadeIns == 1 && r.loud == 1 && r.stamps == 0);
        r.Pass();
        r.Pass();
        r.Pass();
        r.Pass();
        Check("title: one fade-in only", r.fadeIns == 1);
    }
    {
        Run r;
        r.s.trigger = true;
        r.Pass();
        r.Until(Step::Stamp);
        r.s.stampEnded = true;
        r.s.stampTook = 3;
        r.s.stampAsked = 3;
        r.Pass();
        r.s.title = true;
        r.Pass();
        Check("title: while placing: fades in", r.fadeIns == 1 && r.q.step() == Step::FadeIn);
    }
    {
        Run r;
        r.s.trigger = true;
        r.s.now = 0;  // the tick at 0 still starts
        r.q.Update(r.s);
        Check("tick 0: started", r.q.step() == Step::FadeOut && r.q.startedAt() != 0);
    }
}

// Bout 256: placed, then moved back 257 m by the game under the black.
void TestStay() {
    const auto placed = [](Run& r) {
        r.s.trigger = true;
        r.Pass();
        r.Until(Step::Stamp);
        r.s.stampEnded = true;
        r.s.stampTook = 254;
        r.s.stampAsked = 254;
        r.Pass();
        r.s.placeEnded = true;
        r.s.placeDone = true;
        r.s.placeGround = true;
        r.Pass();
    };
    {
        Run r;
        placed(r);
        Check("stay: watching", r.q.step() == Step::Stay && r.places == 1);
        r.s.jinFromShore = 25700.0f;  // back where the dismount was
        r.Pass();
        Check("stay: moved away: placed again", r.q.step() == Step::Place && r.places == 2 && r.q.replaces() == 1);
        Check("stay: moved away: said", r.last.why && Has(r.last.why, "257 m away") && Has(r.last.why, "(1 of 3)"));
        Check("stay: still black, not loud", r.q.black() && r.fadeIns == 0 && r.loud == 0);
        r.s.jinFromShore = 300.0f;  // the second place held
        r.Pass();
        Check("stay: placed again: watched again", r.q.step() == Step::Stay);
        r.Until(Step::FadeIn);
        Check("stay: stayed: fades in", r.fadeIns == 1 && !r.q.failed() && !r.q.strayed());
        r.Until(Step::Done);
        const std::string line = r.q.Summary(r.s.now, nullptr);
        Check("stay: summary: placed again once", Has(line, "placed again 1 time") && !Has(line, "NOT on the shore"));
    }
    {
        Run r;
        placed(r);
        r.s.jinFromShore = 25700.0f;  // the game keeps moving him back
        r.Until(Step::FadeIn, 200);
        Check("stray: placed again at most 3 times", r.q.replaces() == kMostReplaces && r.places == 1 + kMostReplaces);
        Check("stray: still faded in (the grown Jin)", r.fadeIns == 1 && r.q.strayed());
        r.Until(Step::Done);
        Check("stray: summary says so", Has(r.q.Summary(r.s.now, nullptr), "(the game kept moving him: NOT on the shore)"));
        Check("stray: within the whole cap", r.s.now - r.q.startedAt() <= kMostBlackMs);
    }
    {
        Run r;
        placed(r);
        r.s.jinRead = false;
        const uint64_t at = r.s.now;
        r.Until(Step::FadeIn);
        Check("stay: his place unread: goes on after its time", r.fadeIns == 1 && r.s.now - at >= kStayMostMs - 1000);
    }
    {
        // Within the stray distance: not placed again.
        Run r;
        placed(r);
        r.s.jinFromShore = kStrayCm - 100.0f;
        r.Until(Step::FadeIn);
        Check("stay: a few metres off is on the shore", r.places == 1 && r.fadeIns == 1);
    }
}

// Bout 256: the game's own fade held black after the stamp; the mod's fade-in showed black.
void TestGameBlack() {
    Check("game black: the fade in is 3 s", kFadeInSeconds == 3.0f);
    {
        Run r;
        r.s.trigger = true;
        r.s.gameBlack = true;  // the dismount's black fill
        r.Pass();
        r.Until(Step::Stamp);
        Check("game black: not touched before the stamp", r.letGos == 0);
        r.s.stampEnded = true;
        r.s.stampTook = 254;
        r.s.stampAsked = 254;
        r.Pass();
        Check("game black: let go at the stamp's end", r.letGos == 1 && r.last.letGoGameBlack && r.places == 1);
        r.s.gameBlack = false;  // it let go
        r.s.placeEnded = true;
        r.s.placeDone = true;
        r.Until(Step::FadeIn);
        Check("game black: then the view comes back", r.fadeIns == 1 && r.letGos == 1 && !r.q.failed());
        r.Until(Step::Done);
        Check("game black: in the summary", Has(r.q.Summary(r.s.now, nullptr), "the game's own black let go 1 time") &&
                                                !Has(r.q.Summary(r.s.now, nullptr), "STILL"));
    }
    {
        // Held again (or not let go at once): the black stays until it lets go.
        Run r;
        r.s.trigger = true;
        r.s.gameBlack = true;
        r.Pass();
        r.Until(Step::Stamp);
        r.s.stampEnded = true;
        r.s.stampTook = 254;
        r.s.stampAsked = 254;
        r.s.placeEnded = true;
        r.s.placeDone = true;
        r.Until(Step::GameView);
        Check("game black: held at the check: the game's view step", r.q.step() == Step::GameView && r.fadeIns == 0 &&
                                                                    r.q.black() && r.last.letGoGameBlack);
        Check("game black: said", r.last.why && Has(r.last.why, "letting it go"));
        r.Pass(kGameClearEveryMs);
        Check("game black: let go again after its time", r.last.letGoGameBlack);
        r.s.gameBlack = false;
        r.Pass();
        Check("game black: let go: fades in", r.q.step() == Step::FadeIn && r.fadeIns == 1 && !r.q.failed() &&
                                                 Has(r.last.why, "let go"));
    }
    {
        // Never lets go: fade in anyway after kGameViewMostMs, loudly.
        Run r;
        r.s.trigger = true;
        r.s.gameBlack = true;
        r.Pass();
        r.Until(Step::Stamp);
        r.s.stampEnded = true;
        r.s.stampTook = 254;
        r.s.stampAsked = 254;
        r.s.placeEnded = true;
        r.s.placeDone = true;
        r.Until(Step::GameView);
        const uint64_t at = r.s.now;
        r.Until(Step::FadeIn);
        Check("game black: never: fades in loud", r.fadeIns == 1 && r.q.failed() && r.q.gameBlackLeft() &&
                                                     Has(r.q.failure(), "still holds the view black"));
        Check("game black: never: after its time", r.s.now - at >= kGameViewMostMs);
        Check("game black: never: let go at most its count", r.letGos <= kMostGameClears && r.q.gameClears() == r.letGos);
        r.Until(Step::Done);
        Check("game black: never: summary", Has(r.q.Summary(r.s.now, nullptr), "(STILL holding)"));
    }
    {
        // The stamp took nothing: the game's own black is its own (its scenes go on): left alone.
        Run r;
        r.s.trigger = true;
        r.s.gameBlack = true;
        r.Pass();
        r.Until(Step::Stamp);
        r.s.stampEnded = true;
        r.Until(Step::Done);
        Check("game black: nothing stamped: never let go", r.letGos == 0 && r.fadeIns == 1);
    }
}

// The game's full-screen fade, as GameFade.h reads it (bytes as the game lays them out).
void TestGameFade() {
    using namespace tsv::gamefade;
    uint8_t b[kFadeBytes] = {};
    const auto layer = [&](int i, int32_t state, float alpha) {
        uint8_t* l = b + kLayersAt + i * kLayerSize;
        std::memcpy(l, &state, 4);
        const float one = 1.0f;
        std::memcpy(l + 0x8, &one, 4);
        std::memcpy(l + 0x2C, &alpha, 4);  // the colour it fades to, alpha
    };
    Fade f = Parse(b);
    Check("fade: all clear: not black", !HoldsBlack(f) && ClearMask(f) == 0);
    // Bout 256: a layer holds opaque black, the colour shown opaque, the black byte set.
    layer(1, kHolding, 1.0f);
    const float shown = 1.0f;
    std::memcpy(b + kAlphaAt, &shown, 4);
    b[kBlackAt] = 1;
    f = Parse(b);
    Check("fade: holding: black", HoldsBlack(f) && f.black && f.layers[1].state == kHolding);
    Check("fade: holding: layer 1 to let go", ClearMask(f) == 0x2u);
    Check("fade: the warp's reset covers layers 1 and 2", (ClearMask(f) & kResetMask) == ClearMask(f));
    Check("fade: describe", Has(Describe(f), "layer 1 holding") && Has(Describe(f), "the world not drawn"));
    // Fading to opaque on layer 0 (the warp's reset skips it: written the same way).
    layer(0, kFading, 1.0f);
    f = Parse(b);
    Check("fade: layer 0 covering too", ClearMask(f) == 0x3u && (ClearMask(f) & ~kResetMask) == 0x1u);
    // A clear layer holding (a tint, not black), the black byte unset: not the black.
    std::memset(b, 0, sizeof(b));
    layer(2, kHolding, 0.3f);
    f = Parse(b);
    Check("fade: a light tint is not the black", !HoldsBlack(f) && ClearMask(f) == 0);
    // Fading back is letting go already.
    layer(2, kFadingBack, 0.0f);
    f = Parse(b);
    Check("fade: fading back is not covering", ClearMask(f) == 0);
    // The idle layer as the game's reset leaves it.
    uint8_t idle[kLayerSize];
    std::memset(idle, 0xCD, sizeof(idle));
    IdleLayerBytes(idle);
    int32_t st = -1;
    float step = 0.0f, a = -1.0f;
    std::memcpy(&st, idle, 4);
    std::memcpy(&step, idle + 0x8, 4);
    std::memcpy(&a, idle + 0x2C, 4);
    Check("fade: idle layer: state 0, step 1, clear", st == kIdle && step == 1.0f && a == 0.0f);
    // The pieces: the world mode reads this fade's +0x10, the layers' size and place.
    Check("fade: the world mode's black is the fade's +0x10",
          kPieces[kPieceWorldMode].dataRva == kPieces[kPieceFade].dataRva + kBlackAt);
    Check("fade: 3 layers of 0x30 from +0x20", kFadeBytes == 0xB0);
    for (const auto& p : kPieces) {
        Check("fade: each pattern parses", tsv::pieces::PatternSize(p.pattern) > 0);
    }
}

// Iki stays out (IkiGate.h): never asked by the stamp, the watch names what moved.
void TestIki() {
    using namespace tsv::ikigate;
    for (size_t i = 0; i < sizeof(kCamps) / sizeof(kCamps[0]); ++i) {
        for (size_t j = i + 1; j < sizeof(kCamps) / sizeof(kCamps[0]); ++j) {
            Check("iki: camps distinct", kCamps[i].id != kCamps[j].id);
        }
    }
    for (size_t i = 0; i < sizeof(kGate) / sizeof(kGate[0]); ++i) {
        Check("iki: gate names are missions or tasks", kGate[i].name[0] == 'm' || kGate[i].name[0] == 't');
        Check("iki: a gate is not a camp", !Camp(kGate[i].id));
    }
    Check("iki: bout 256's roadblocks", Camp(0x2730C68A28A99CF0ull) && Camp(0xEFF2A071D554E8D8ull) &&
                                            Camp(0xF708152D180C2C7Eull) && Camp(0xFA4AB4B6C8C0D548ull));
    Check("iki: the unlock is the gate", Gate(0x8C216CB4CF970C43ull) && Never(0x8C216CB4CF970C43ull));
    Check("iki: 0 is nothing", !Never(0));
    // The prologue's own lists never name Iki (the stamp never asks it).
    for (const MissionPlan& m : kMissions) Check("iki: not a prologue mission", !Never(m.id));
    for (const tsv::storystamp::Named& n : kLoose) Check("iki: not a loose task", !Never(n.id));
    for (const tsv::storystamp::Named& n : kGifts) Check("iki: not a gift", !Never(n.id));
    // The watch: a graph with Iki's start shut, then bout 256's.
    std::vector<Row> rows = Graph(20);
    uint64_t next = 0x900000;
    const auto add = [&](uint64_t id, uint64_t mission, int32_t graph, int32_t row) {
        Row r;
        r.word = static_cast<uint32_t>(rows.size());
        r.id = id;
        r.mission = mission;
        r.slot = mission ? 400 : -1;
        r.graph = graph;
        r.row = row;
        rows.push_back(r);
    };
    for (int i = 0; i < 4; ++i) add(next++, 0x31316BFA139EB4F3ull, kUnavailable, kRowNone);  // m_gp_iki_onboard
    add(0x8C216CB4CF970C43ull, 0, kUnread, kRowNone);  // t_iki_unlock
    Check("iki: shut", IkiMoved(rows).empty());
    // A plan on this graph asks nothing of Iki's.
    for (const Request& q : MakePlan(rows, true).requests) {
        Check("iki: the plan never asks Iki", !Never(q.id) && q.mission != 0x31316BFA139EB4F3ull);
    }
    for (Row& r : rows) {
        if (r.mission == 0x31316BFA139EB4F3ull) r.graph = kComplete, r.row = kRowComplete;
        if (r.id == 0x8C216CB4CF970C43ull) r.row = kRowComplete;
    }
    const std::string moved = IkiMoved(rows);
    Check("iki: bout 256's start named", Has(moved, "m_gp_iki_onboard Complete") && Has(moved, "t_iki_unlock complete"));
}

}  // namespace

// Bout 260: the ride's cutscene skipped, Jin still in the saddle at the stamp's end. The game's
// dismount pressed under the black until he is on foot; then placed alone (the horse stays).
void Stamped(Run* r) {
    r->s.trigger = true;
    r->Pass();
    r->Until(Step::Stamp);
    r->s.stampEnded = true;
    r->s.stampTook = 120;
    r->s.stampAsked = 124;
}

void TestDismount() {
    {
        Run r;
        r.s.riding = 1;
        Stamped(&r);
        r.Pass();
        Check("dismount: riding at the stamp's end: dismount, not place",
              r.q.step() == Step::Dismount && r.dismounts == 1 && r.places == 0 && r.q.black());
        Check("dismount: said", r.last.why && Has(r.last.why, "pressing the game's dismount") &&
                                    Has(r.last.why, "horse stays"));
        r.Pass(500);
        Check("dismount: not pressed again at once", r.dismounts == 1);
        r.Pass(1000);
        Check("dismount: still riding: pressed again", r.dismounts == 2 && r.q.step() == Step::Dismount);
        r.s.riding = 0;
        r.Pass(100);
        Check("dismount: off: the dismount let finish first", r.q.step() == Step::Dismount && r.places == 0 &&
                                                                  r.last.why && Has(r.last.why, "off the horse"));
        r.Pass(500);
        Check("dismount: settling", r.q.step() == Step::Dismount && r.places == 0);
        r.Until(Step::Place);
        Check("dismount: on foot: placed alone", r.places == 1 && r.withMount == 0 && r.q.dismounted() &&
                                                     !r.q.dismountFailed());
        Check("dismount: settled its time", r.last.why && Has(r.last.why, "alone"));
        Check("dismount: no more presses", r.dismounts == 2 && r.loud == 0);
        r.s.placeEnded = r.s.placeDone = r.s.placeGround = true;
        r.Until(Step::Done);
        Check("dismount: done, not failed", r.q.step() == Step::Done && !r.q.failed() && r.summaries == 1);
        const std::string line = r.q.Summary(r.s.now, nullptr);
        Check("dismount: summary", Has(line, "taken off the horse (2 dismount presses)") &&
                                       Has(line, "dismount "));
    }
    {
        Run r;  // the non-skip path: thrown off by the archer, on foot at the stamp's end
        r.s.riding = 0;
        Stamped(&r);
        r.Pass();
        Check("dismount: on foot: placed at once", r.q.step() == Step::Place && r.places == 1 &&
                                                       r.dismounts == 0 && r.withMount == 0);
        Check("dismount: on foot said", r.last.why && Has(r.last.why, "on foot"));
    }
    {
        Run r;  // his ride unread: placed (no horse moved)
        r.s.riding = -1;
        Stamped(&r);
        r.Pass();
        Check("dismount: unread: placed", r.q.step() == Step::Place && r.dismounts == 0 && r.withMount == 0);
    }
    {
        Run r;  // the dismount never takes: placed with the horse, loudly, after its time
        r.s.riding = 1;
        Stamped(&r);
        r.Pass();
        const uint64_t from = r.s.now;
        r.Until(Step::Place, 100);
        Check("dismount: never off: placed after its time", r.q.step() == Step::Place &&
                                                                r.s.now - from >= kDismountMostMs);
        Check("dismount: never off: presses capped", r.dismounts == kMostDismountPresses);
        Check("dismount: never off: the horse goes with him", r.withMount == 1 && r.q.dismountFailed() &&
                                                                  r.loud == 1);
        r.s.placeEnded = r.s.placeDone = true;
        r.Pass();
        Check("dismount: never off: not a failure of the sequence", r.q.step() == Step::Stay && !r.q.failed());
        r.s.jinFromShore = kStrayCm + 100.0f;
        r.Pass();
        Check("dismount: never off: placed again with the horse, no new presses",
              r.q.step() == Step::Place && r.withMount == 2 && r.dismounts == kMostDismountPresses);
        Check("dismount: summary says not off",
              Has(r.q.Summary(r.s.now, nullptr), "NOT taken off the horse (placed with it)"));
    }
    {
        Run r;  // back in the saddle after the place: off again before the place again
        r.s.riding = 0;
        Stamped(&r);
        r.Pass();
        r.s.placeEnded = r.s.placeDone = true;
        r.Pass();
        r.s.riding = 1;
        r.s.jinFromShore = kStrayCm + 100.0f;
        r.Pass();
        Check("dismount: moved away riding: the dismount first", r.q.step() == Step::Dismount &&
                                                                     r.dismounts == 1 && r.places == 1);
    }
    {
        Run r;  // the title mid-dismount
        r.s.riding = 1;
        Stamped(&r);
        r.Pass();
        r.s.title = true;
        r.Pass();
        Check("dismount: the title: fades in", r.q.step() == Step::FadeIn && r.q.failed());
    }
}

// The game's stray pause (GamePause.h; 2026-12-11, stuck on the shore): what counts as stray,
// and when the sequence lets it go.
void TestStrayPause() {
    using tsv::gamepause::Counts;
    using tsv::gamepause::Stray;
    Check("pause: unread", Stray(Counts{}, false) == -1);
    Check("pause: none", Stray(Counts{0, 0, 0, 0}, false) == 0);
    Check("pause: the shore's (count 1, no reason)", Stray(Counts{1, 0, 0, 0}, false) == 1);
    Check("pause: two stray", Stray(Counts{2, 0, 0, 0}, false) == 2);
    Check("pause: an options menu is a reason", Stray(Counts{2, 0, 0, 1}, false) == 0);
    Check("pause: a cutscene's reasons 1 and 2", Stray(Counts{2, 1, 2, 1}, false) == 0 &&
                                                    Stray(Counts{1, 0, 1, 0}, false) == 0);
    Check("pause: a menu screen up", Stray(Counts{1, 0, 0, 0}, true) == 0);
    Check("pause: describe", Has(tsv::gamepause::Describe(Counts{1, 0, 0, 0}),
                                 "count 1 (reason 1: 0, reason 2: 0, options menus: 0)"));
    {
        // The shore's run: the warp's pause from the stamp on; let go only as the view comes back.
        Run r;
        r.s.trigger = true;
        r.Pass();
        r.Until(Step::Stamp);
        r.s.strayPauses = 1;
        r.s.stampEnded = true;
        r.s.stampTook = 237;
        r.s.stampAsked = 237;
        r.s.placeEnded = true;
        r.s.placeDone = true;
        r.Pass();
        Check("pause: not under the stamp or the place", r.pauseLetGos == 0);
        r.Until(Step::FadeIn);
        Check("pause: let go with the fade in, the same pass", r.fadeIns == 1 && r.last.letGoPauses &&
                                                                r.pauseLetGos == 1);
        r.s.strayPauses = 0;  // it let go
        r.Until(Step::Done);
        Check("pause: once is enough", r.pauseLetGos == 1);
        Check("pause: in the summary", Has(r.q.Summary(r.s.now, nullptr), "the game's stray pause let go (1 pass"));
        Check("pause: watched after done", r.q.PauseWatch(r.s.now));
        r.s.strayPauses = 1;  // back (the warp's pause late)
        r.Pass();
        Check("pause: late, after done: let go", r.last.letGoPauses && r.pauseLetGos == 2);
        r.Pass(kPauseWatchMs);
        Check("pause: the watch ends", !r.q.PauseWatch(r.s.now));
        const int before = r.pauseLetGos;
        r.Pass();
        Check("pause: not after the watch", r.pauseLetGos == before);
    }
    {
        // Never lets go: at most kMostPauseLetGos passes, kPauseLetGoEveryMs apart.
        Run r;
        r.s.trigger = true;
        r.Pass();
        r.Until(Step::Stamp);
        r.s.strayPauses = 1;
        r.s.stampEnded = true;
        r.s.stampTook = 10;
        r.s.stampAsked = 10;
        r.s.placeEnded = true;
        r.s.placeDone = true;
        r.Until(Step::FadeIn);
        r.Pass(kPauseLetGoEveryMs / 2);
        Check("pause: not again before its time", r.pauseLetGos == 1);
        for (int i = 0; i < 100; ++i) r.Pass(kPauseLetGoEveryMs);
        Check("pause: at most its count", r.pauseLetGos == kMostPauseLetGos && r.q.pauseLetGos() == kMostPauseLetGos);
    }
    {
        // A stamp that took nothing: the game's pauses are its own.
        Run r;
        r.s.trigger = true;
        r.s.strayPauses = 1;
        r.Pass();
        r.Until(Step::Stamp);
        r.s.stampEnded = true;
        r.Until(Step::Done);
        r.Pass();
        Check("pause: nothing stamped: never let go", r.pauseLetGos == 0 && r.fadeIns == 1 && !r.q.PauseWatch(r.s.now));
    }
    {
        // Unread counts (another build): nothing.
        Run r;
        r.s.trigger = true;
        r.s.strayPauses = -1;
        r.Pass();
        r.Until(Step::Stamp);
        r.s.stampEnded = true;
        r.s.stampTook = 5;
        r.s.stampAsked = 5;
        r.s.placeEnded = true;
        r.s.placeDone = true;
        r.Until(Step::Done);
        Check("pause: unread: never let go", r.pauseLetGos == 0);
    }
}

int main() {
    TestWords();
    TestGuard();
    TestMarkers();
    TestTrigger();
    TestSkipTrigger();
    TestOwnDismount();
    TestHappy();
    TestTimeouts();
    TestFailures();
    TestAdult();
    TestStay();
    TestGameBlack();
    TestGameFade();
    TestIki();
    TestDismount();
    TestStrayPause();
    std::printf("spirit_start_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
