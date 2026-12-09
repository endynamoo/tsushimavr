// Offline checks for the spirit start (src/game/SpiritStart.h, docs/STORY-STAMP.md "Spirit
// start"): story.txt's at_grant / at_start, the at-grant guard (the beach under way passes), the
// grant's markers, the sequence (watch, fade out, stamp, place, fade in) with its timeouts, the
// failures that fade back in at once, the title, noshore, and the summary line.
//
//   build\bin\spirit_start_selftest.exe

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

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

// The game side, as a test drives it.
struct Run {
    Sequence q;
    Seen s;
    int fadeOuts = 0, stamps = 0, places = 0, fadeIns = 0, summaries = 0, loud = 0;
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
    r.s.grant = true;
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
    Check("happy: placed: fades in", r.fadeIns == 1 && r.q.step() == Step::FadeIn && !r.q.failed());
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
    Check("happy: summary unread place", Has(r.q.Summary(r.s.now, nullptr), "Jin's place did not read"));
    r.q.Reset();
    Check("happy: reset watches again", r.q.step() == Step::Watch && r.q.took() == 0);
}

void TestTimeouts() {
    {
        Run r;
        r.s.grant = true;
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
        r.s.grant = true;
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
        r.s.grant = true;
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
        r.s.grant = true;
        r.Pass();
        r.Until(Step::Stamp);
        r.s.stampEnded = true;  // took nothing
        r.Pass();
        Check("fail: nothing taken: fades in at once, Jin not moved",
              r.fadeIns == 1 && r.places == 0 && r.loud == 1 && r.q.step() == Step::FadeIn);
    }
    {
        Run r;
        r.s.grant = true;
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
        r.s.grant = true;
        r.Pass();
        r.Until(Step::Stamp);
        r.s.stampEnded = true;
        r.s.stampTook = 3;
        r.s.stampAsked = 3;
        r.Pass();
        r.s.placeEnded = true;
        r.s.placeDone = true;  // no ground
        r.Pass();
        Check("no ground: fades in, not a failure", r.fadeIns == 1 && r.loud == 0 && !r.q.failed() && !r.q.ground());
    }
    {
        Run r;
        r.s.grant = true;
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
        r.s.grant = true;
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
        r.s.grant = true;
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
        r.s.grant = true;
        r.s.now = 0;  // the tick at 0 still starts
        r.q.Update(r.s);
        Check("tick 0: started", r.q.step() == Step::FadeOut && r.q.startedAt() != 0);
    }
}

}  // namespace

int main() {
    TestWords();
    TestGuard();
    TestMarkers();
    TestHappy();
    TestTimeouts();
    TestFailures();
    std::printf("spirit_start_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
