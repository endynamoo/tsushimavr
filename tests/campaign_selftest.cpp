// Offline checks for the campaign's rules (src/game/Campaign.h): which places count, when a
// region is liberated, the chapter (forward only), the gear cap proposal, the gates, the War
// page's line and the progress's text.
//   build\bin\campaign_selftest.exe

#include <cstdio>
#include <string>
#include <vector>

#include "game/Campaign.h"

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

using namespace tsv;
using campaign::Progress;
using campaign::Region;
using campaign::Tally;
using territory::Kind;
using territory::Place;
using territory::State;

// y in metres, inside each region by KiLevel's default borders (-2470, 2150).
constexpr float kIzuharaM = -4000.0f, kToyotamaM = 0.0f, kKamiagataM = 4000.0f;

Place P(uint64_t id, Kind k, float yM, State s = State::Occupied, int fort = 0, int restore = 0) {
    Place p;
    p.id = id;
    p.kind = k;
    p.x = 1000.0f;
    p.y = yM * 100.0f;
    p.state = s;
    p.fort = fort;
    p.restore = restore;
    p.placed = true;
    return p;
}

const kilevel::Config kCfg{};

void TestCounting() {
    using territory::Phase;
    Check("village counts", campaign::Counts(Kind::Village));
    Check("fortress counts", campaign::Counts(Kind::Fortress));
    Check("camp does not count", !campaign::Counts(Kind::Camp));
    Check("other does not count", !campaign::Counts(Kind::Other));
    Check("freed is free", campaign::Free(Phase::Freed));
    Check("restored is free", campaign::Free(Phase::Restored));
    Check("thriving is free", campaign::Free(Phase::Thriving));
    Check("under threat still free", campaign::Free(Phase::UnderThreat));
    Check("held not free", !campaign::Free(Phase::Held));
    Check("dug in not free", !campaign::Free(Phase::DugIn3));
    Check("contested not free", !campaign::Free(Phase::Contested));
    Check("retaken not free", !campaign::Free(Phase::Retaken));
}

void TestTally() {
    std::vector<Place> ps = {
        P(1, Kind::Village, kIzuharaM, State::Freed),
        P(2, Kind::Village, kIzuharaM, State::Occupied, 2),
        P(3, Kind::Fortress, kIzuharaM, State::Clearing),
        P(4, Kind::Camp, kIzuharaM, State::Freed),
        P(5, Kind::Camp, kIzuharaM),
        P(6, Kind::Village, kToyotamaM, State::Lost),
        P(7, Kind::Village, kKamiagataM, State::Raided),
        P(8, Kind::Other, kIzuharaM, State::Freed),
    };
    Place unplaced = P(9, Kind::Village, kIzuharaM, State::Freed);
    unplaced.placed = false;
    ps.push_back(unplaced);

    const Tally iz = campaign::TallyRegion(ps, kCfg, Region::Izuhara);
    Check("izuhara places", iz.places == 3);
    Check("izuhara free", iz.free == 1);
    Check("izuhara villages", iz.villages == 2 && iz.villagesFree == 1);
    Check("izuhara fortresses", iz.fortresses == 1 && iz.fortressesFree == 0);
    Check("izuhara camps on the side", iz.camps == 2 && iz.campsFree == 1);
    Check("izuhara none retaken", iz.retaken == 0);
    Check("izuhara not liberated", !campaign::Liberated(iz));

    const Tally to = campaign::TallyRegion(ps, kCfg, Region::Toyotama);
    Check("toyotama retaken counted", to.places == 1 && to.retaken == 1 && to.free == 0);

    const Tally ka = campaign::TallyRegion(ps, kCfg, Region::Kamiagata);
    Check("kamiagata raided is free", ka.places == 1 && ka.free == 1);
    Check("kamiagata liberated under a raid", campaign::Liberated(ka));

    // Borders come from KiLevel's config: moving the south border north moves Toyotama's village
    // at y 0 into Izuhara.
    kilevel::Config moved;
    moved.borderM[0] = 100.0f;
    const Tally iz2 = campaign::TallyRegion(ps, moved, Region::Izuhara);
    Check("border tuning moves places", iz2.places == 4 && iz2.retaken == 1);
}

void TestLiberated() {
    Check("empty region not liberated", !campaign::Liberated(Tally{}));
    Tally t;
    t.places = 3; t.free = 3;
    Check("all free liberated", campaign::Liberated(t));
    t.free = 2;
    Check("one held blocks", !campaign::Liberated(t));
    t.free = 3; t.retaken = 1;  // cannot happen from a real tally, but the rule says retaken blocks
    Check("retaken blocks", !campaign::Liberated(t));

    // Built from places: a region with only camps freed has nothing counted, so not liberated.
    std::vector<Place> camps = {P(1, Kind::Camp, kIzuharaM, State::Freed)};
    Check("camps only: not liberated", !campaign::Liberated(campaign::TallyRegion(camps, kCfg, Region::Izuhara)));

    std::vector<Place> all = {
        P(1, Kind::Village, kIzuharaM, State::Freed, 0, 3),
        P(2, Kind::Village, kIzuharaM, State::Freed, 0, 2),
        P(3, Kind::Fortress, kIzuharaM, State::Freed),
        P(4, Kind::Camp, kIzuharaM),  // a held camp does not block
    };
    const Tally a = campaign::TallyRegion(all, kCfg, Region::Izuhara);
    Check("all villages and fortress freed: liberated", campaign::Liberated(a));
    Check("trial open with a freed fortress", campaign::TrialOpen(a));

    std::vector<Place> noFort = {P(1, Kind::Village, kIzuharaM, State::Freed)};
    const Tally nf = campaign::TallyRegion(noFort, kCfg, Region::Izuhara);
    Check("no fortress: liberated", campaign::Liberated(nf));
    Check("no fortress: no trial", !campaign::TrialOpen(nf));
}

void TestChapters() {
    Progress p;
    Check("start chapter 1", campaign::Chapter(p) == 1);
    Check("not won", !campaign::Won(p));

    bool none[3] = {false, false, false};
    Check("nothing: no move", !campaign::Advance(&p, none, false) && campaign::Chapter(p) == 1);

    bool outOfOrder[3] = {false, true, false};
    Check("toyotama first: no move", !campaign::Advance(&p, outOfOrder, false) && p.regionsTaken == 0);

    bool khanEarly[3] = {true, false, false};
    Check("izuhara: chapter 2", campaign::Advance(&p, khanEarly, true) && campaign::Chapter(p) == 2);
    Check("khan before the regions ignored", !p.khanBeaten);

    bool both[3] = {true, true, false};
    Check("toyotama: chapter 3", campaign::Advance(&p, both, false) && campaign::Chapter(p) == 3);

    // Retaken: Izuhara no longer liberated. The chapter stays (forward only).
    bool lost[3] = {false, true, false};
    Check("retaken: no move", !campaign::Advance(&p, lost, false));
    Check("retaken: chapter kept", campaign::Chapter(p) == 3 && p.regionsTaken == 2);

    bool all[3] = {true, true, true};
    Check("kamiagata: chapter 4", campaign::Advance(&p, all, false) && campaign::Chapter(p) == 4);
    Check("khan open", campaign::KhanOpen(p));
    Check("khan beaten: won", campaign::Advance(&p, none, true) && campaign::Won(p));
    Check("won chapter is 5", campaign::Chapter(p) == campaign::kChapters + 1);

    // Two regions at once (Toyotama freed earlier, then Izuhara).
    Progress q;
    Check("two at once", campaign::Advance(&q, both, false) && q.regionsTaken == 2 && campaign::Chapter(q) == 3);

    Check("null progress", !campaign::Advance(nullptr, all, true));

    Region r = Region::Kamiagata;
    Check("chapter 1 region", campaign::ChapterRegion(1, &r) && r == Region::Izuhara);
    Check("chapter 3 region", campaign::ChapterRegion(3, &r) && r == Region::Kamiagata);
    Check("chapter 4 no region", !campaign::ChapterRegion(4, &r));
    Check("chapter 0 no region", !campaign::ChapterRegion(0, &r));
}

void TestCaps() {
    Progress p;
    Check("proposal chapter 1", campaign::ProposedGearCap(p) == 50);
    p.regionsTaken = 1;
    Check("proposal chapter 2", campaign::ProposedGearCap(p) == 80);
    p.regionsTaken = 2;
    Check("proposal chapter 3", campaign::ProposedGearCap(p) == 110);
    p.regionsTaken = 3;
    Check("proposal chapter 4 is 120", campaign::ProposedGearCap(p) == 120);
    p.khanBeaten = true;
    Check("won keeps 120", campaign::ProposedGearCap(p) == 120);
    Check("caps rise", campaign::kProposedGearCap[0] < campaign::kProposedGearCap[1] &&
                           campaign::kProposedGearCap[1] < campaign::kProposedGearCap[2] &&
                           campaign::kProposedGearCap[2] <= campaign::kProposedGearCap[3]);

    // Not approved yet: a build keeps GearGame.h's 120 in every chapter.
    Progress start;
    if (!campaign::kCapsApproved) {
        Check("shipped cap unchanged at start", campaign::ShippedGearCap(start) == 120);
        Check("shipped cap unchanged later", campaign::ShippedGearCap(p) == 120);
    } else {
        Check("approved cap follows the proposal", campaign::ShippedGearCap(start) == campaign::kProposedGearCap[0]);
    }
}

void TestGates() {
    Progress p;
    Check("izuhara open at start", campaign::RegionOpen(p, Region::Izuhara));
    Check("toyotama shut at start", !campaign::RegionOpen(p, Region::Toyotama));
    Check("khan shut at start", !campaign::KhanOpen(p));
    p.regionsTaken = 1;
    Check("toyotama open after izuhara", campaign::RegionOpen(p, Region::Toyotama));
    Check("kamiagata still shut", !campaign::RegionOpen(p, Region::Kamiagata));
    Check("izuhara stays open", campaign::RegionOpen(p, Region::Izuhara));
    Check("count is not a region", !campaign::RegionOpen(p, Region::Count));

    // A retaken village closes the trial; freeing it again reopens it.
    std::vector<Place> ps = {P(1, Kind::Village, kIzuharaM, State::Lost), P(2, Kind::Fortress, kIzuharaM, State::Freed)};
    Check("trial shut while retaken", !campaign::TrialOpen(campaign::TallyRegion(ps, kCfg, Region::Izuhara)));
    ps[0].state = State::Freed;
    Check("trial reopens", campaign::TrialOpen(campaign::TallyRegion(ps, kCfg, Region::Izuhara)));
}

void TestLine() {
    Progress p;
    Tally t;
    t.places = 6; t.free = 3;
    Check("line chapter 1", campaign::ChapterLine(p, t, 50) == "Chapter 1: Izuhara. 3 of 6 places free. Gear cap 50.");
    p.regionsTaken = 1;
    t.places = 7; t.free = 7; t.retaken = 1;
    Check("line retaken", campaign::ChapterLine(p, t, 80) ==
                              "Chapter 2: Toyotama. 7 of 7 places free, 1 retaken. Gear cap 80.");
    Check("line no places", campaign::ChapterLine(p, Tally{}, 120) ==
                                "Chapter 2: Toyotama. No places found yet. Gear cap 120.");
    p.regionsTaken = 3;
    Check("line khan", campaign::ChapterLine(p, t, 120) == "Chapter 4: the Khan. Every region free. Gear cap 120.");
    p.khanBeaten = true;
    Check("line won", campaign::ChapterLine(p, t, 120) == "The island is free. Gear cap 120.");

    // Plain words only: no he/his/Jin in any line the page shows.
    const std::string lines[] = {
        campaign::ChapterLine(Progress{}, t, 50),
        campaign::ChapterLine(p, t, 120),
    };
    bool neutral = true;
    for (const std::string& l : lines) {
        for (const char* w : {" he ", " his ", " him ", "Jin", " she ", " her "}) {
            if (l.find(w) != std::string::npos) neutral = false;
        }
    }
    Check("line gender-neutral", neutral);
}

void TestSave() {
    Progress p;
    p.regionsTaken = 2;
    Progress q;
    Check("save round trip", campaign::LoadProgress(campaign::SaveProgress(p), &q) && q.regionsTaken == 2 && !q.khanBeaten);
    p.regionsTaken = 3; p.khanBeaten = true;
    Check("save won", campaign::LoadProgress(campaign::SaveProgress(p), &q) && campaign::Won(q));
    Check("bad text resets", !campaign::LoadProgress("nonsense", &q) && q.regionsTaken == 0 && !q.khanBeaten);
    Check("empty text resets", !campaign::LoadProgress("", &q) && campaign::Chapter(q) == 1);
    Check("clamped high", campaign::LoadProgress("campaign 1 9 0", &q) && q.regionsTaken == 3);
    Check("clamped low", campaign::LoadProgress("campaign 1 -4 1", &q) && q.regionsTaken == 0 && !q.khanBeaten);
    Check("null out", !campaign::LoadProgress("campaign 1 1 0", nullptr));
}

void TestUpdate() {
    std::vector<Place> ps;
    Progress p;
    campaign::View v = campaign::Update(&p, ps, kCfg, false);
    Check("update empty book", v.chapter == 1 && !v.moved && !v.liberated[0]);
    Check("update empty line", v.line == "Chapter 1: Izuhara. No places found yet. Gear cap 120.");

    ps = {
        P(1, Kind::Village, kIzuharaM, State::Freed),
        P(2, Kind::Fortress, kIzuharaM, State::Freed),
        P(3, Kind::Village, kToyotamaM),
        P(4, Kind::Village, kToyotamaM, State::Freed),
        P(5, Kind::Fortress, kToyotamaM, State::Occupied, 3),
    };
    v = campaign::Update(&p, ps, kCfg, false);
    Check("update moves to chapter 2", v.moved && v.chapter == 2 && p.regionsTaken == 1);
    Check("update line chapter 2", v.line == "Chapter 2: Toyotama. 1 of 3 places free. Gear cap 120.");
    Check("update cap shipped", v.cap == campaign::ShippedGearCap(p));

    // Izuhara's village retaken: Izuhara not liberated now, the chapter stays.
    ps[0].state = State::Lost;
    v = campaign::Update(&p, ps, kCfg, false);
    Check("update retaken keeps chapter", !v.moved && v.chapter == 2 && !v.liberated[0]);

    // No progress pointer: a one-off read from the book alone.
    v = campaign::Update<std::vector<Place>>(nullptr, ps, kCfg, false);
    Check("update without progress", v.chapter == 1);
}

// As CampaignGame.cpp plays it: the progress beside each save's book, an older book without one, and a
// map only partly read.
void TestPlay() {
    std::vector<Place> ps = {P(1, Kind::Village, kIzuharaM, State::Freed), P(2, Kind::Fortress, kIzuharaM, State::Freed),
                             P(3, Kind::Village, kToyotamaM), P(4, Kind::Village, kKamiagataM)};
    // A book from before the campaign: no file beside it, the chapter worked out from what is free.
    Progress old;
    Check("play: an older book gives its chapter", campaign::Update(&old, ps, kCfg, false).chapter == 2);
    // Two saves: the first has lost a village since (its chapter stays), the second is at the start.
    const std::string first = campaign::SaveProgress(old), second = campaign::SaveProgress(Progress{});
    std::vector<Place> lost = ps;
    lost[0].state = State::Lost;
    std::vector<Place> fresh = ps;
    for (Place& p : fresh) p.state = State::Occupied;
    Progress p;
    Check("play: the first save's chapter kept", campaign::LoadProgress(first, &p) &&
                                                     campaign::Update(&p, lost, kCfg, false).chapter == 2);
    Check("play: the second save's is its own", campaign::LoadProgress(second, &p) &&
                                                    campaign::Update(&p, fresh, kCfg, false).chapter == 1);
    // A village of the save the game has not shown yet: the region must not look liberated without it.
    std::vector<Place> part = ps;
    part[2].state = State::Freed;
    part.push_back(P(5, Kind::Other, 0.0f));  // from the save's file: no kind, no position yet
    part.back().placed = false;
    Check("play: a place not shown yet is seen", campaign::Unread(part) == 1 && campaign::Unread(ps) == 0);
    Progress early;
    Check("play: and would have moved the chapter too far", campaign::Update(&early, part, kCfg, false).chapter == 3);
    // The smith's cap is 120 in every chapter until the owner approves the proposal.
    for (int r = 0; r <= campaign::kRegions; ++r) {
        Progress q;
        q.regionsTaken = r;
        Check("play: the cap stays 120", campaign::kCapsApproved || campaign::ShippedGearCap(q) == 120);
    }
}

}  // namespace

int main() {
    TestPlay();
    TestCounting();
    TestTally();
    TestLiberated();
    TestChapters();
    TestCaps();
    TestGates();
    TestLine();
    TestSave();
    TestUpdate();
    std::printf("campaign_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
