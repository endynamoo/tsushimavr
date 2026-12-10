// Offline checks for the camp catalogue (src/game/Camps.h, docs/CAMPS-AND-FORTRESSES.md):
// grouping by mission, the marker link and its rank, the classes, the centre and radius, the
// camp Jin is in, the sort and the log line.
//   build\bin\camps_selftest.exe

#include <cstdio>
#include <string>
#include <vector>

#include "game/Camps.h"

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

using namespace tsv::camps;

Group Roster(uint64_t mission, int32_t msnk, float xm, float ym, int total, int undefeated, int enemies) {
    Group g;
    g.word = static_cast<uint16_t>(mission & 0x7FFF);
    g.mission = mission;
    g.msnk = msnk;
    g.state = 3;
    g.total = total;
    g.undefeated = undefeated;
    g.enemies = enemies;
    g.placed = true;
    g.at[0] = xm * 100.0f;
    g.at[1] = ym * 100.0f;
    g.at[2] = 10.0f;
    return g;
}

Group Encounter(uint64_t mission, int32_t msnk, float xm, float ym, int alarm) {
    Group g = Roster(mission, msnk, xm, ym, 0, 0, 0);
    g.encounter = true;
    g.alarm = alarm;
    return g;
}

Marker Mark(uint64_t notOccupied, uint64_t occupied, int32_t kind, float xm, float ym) {
    Marker m;
    m.ids[0] = notOccupied;
    m.ids[1] = occupied;
    m.kind = kind;
    m.occupied = occupied ? 1 : 0;
    m.placed = true;
    m.at[0] = xm * 100.0f;
    m.at[1] = ym * 100.0f;
    return m;
}

const Camp* Find(const std::vector<Camp>& v, uint64_t mission) {
    for (const Camp& c : v) {
        if (c.mission == mission) return &c;
    }
    return nullptr;
}

// Today's evidence, in miniature: a Roadblock's garrison (marker 230 m off), a systemic MongolOnly
// camp with no marker, and a kind 14 activity with an Environment mission and no rosters.
void TestBuild() {
    const uint64_t roadblock = 0xB4B18203E4C0BD4Bull, systemic = 0x6DFC05D6A8F43988ull,
                   shrine = 0xE9D9645787EEEF40ull, story = 0x78BC29B5DC89A650ull;
    std::vector<Group> g = {
        Roster(roadblock, kMsnkRoadblock, 100, 0, 2, 2, 2),
        Roster(roadblock, kMsnkRoadblock, 110, 10, 1, 1, 1),
        Roster(roadblock, kMsnkRoadblock, 90, -10, 1, 0, 0),
        Encounter(roadblock, kMsnkRoadblock, 100, 5, 2),
        Roster(systemic, kMsnkSystemicCompletable, -30, 0, 3, 3, 3),
        Encounter(systemic, kMsnkSystemicCompletable, -34, 0, 1),
        Roster(story, 0, 500, 500, 2, 2, 0),
        Roster(0, -1, 1, 1, 1, 1, 1),  // a word that did not resolve: left out
    };
    std::vector<Marker> m = {
        Mark(0, roadblock, kRoadblock, 300, 0),
        Mark(story, 0, kMission, 510, 500),
        Mark(0, shrine, 14, 176, 0),
        Mark(roadblock, 0, 42, 0, 0),  // an activity's NotOccupied slot naming it: ranks lower
    };
    const std::vector<Camp> camps = Build(g, m);
    Check("three camps (the unresolved group and the rosterless shrine are not camps)", camps.size() == 3);
    const Camp* rb = Find(camps, roadblock);
    Check("roadblock found", rb != nullptr);
    if (rb) {
        Check("roadblock: 3 rosters, 1 encounter", rb->rosters == 3 && rb->encounters == 1);
        Check("roadblock: members and undefeated summed", rb->members == 4 && rb->undefeated == 3);
        Check("roadblock: enemies", rb->enemies == 3 && rb->Hostile());
        Check("roadblock: the encounter's alarm", rb->alarm == 2);
        Check("roadblock: a marked camp", rb->cls == Class::MarkedCamp);
        Check("roadblock: its Occupied marker wins", rb->markerKind == kRoadblock && rb->markerSlot == 1);
        Check("roadblock: centre is the median", rb->placed && rb->centre[0] == 10000.0f && rb->centre[1] == 250.0f);
        Check("roadblock: radius is the farthest point", rb->radiusM > 15.9f && rb->radiusM < 16.1f);
    }
    const Camp* sy = Find(camps, systemic);
    Check("systemic found, no marker, systemic class",
          sy && sy->markerKind == -1 && sy->cls == Class::Systemic && sy->rosters == 1 && sy->encounters == 1);
    const Camp* st = Find(camps, story);
    Check("story mission: story class through its MSNK, marker kind Mission (NotOccupied)",
          st && st->cls == Class::Story && st->markerKind == kMission && st->markerSlot == 0);

    // Jin 300 m from the Roadblock's marker, 32 m from the systemic camp (spread 2 m): within
    // the 40 m margin of the systemic one.
    const float jin[3] = {0.0f, 0.0f, 0.0f};
    float d = 0.0f;
    const int in = JinIn(camps, jin, 40.0f, &d);
    Check("Jin is in the systemic camp", in >= 0 && camps[static_cast<size_t>(in)].mission == systemic);
    Check("its distance", d > 31.0f && d < 33.0f);
    Check("a tighter margin: in no camp", JinIn(camps, jin, 20.0f) == -1);
    const float atRoadblock[3] = {10500.0f, 0.0f, 0.0f};
    const int in2 = JinIn(camps, atRoadblock, 40.0f, &d);
    Check("Jin in the Roadblock's garrison, though its marker is 195 m off",
          in2 >= 0 && camps[static_cast<size_t>(in2)].mission == roadblock);
    const float far[3] = {-100000.0f, 0.0f, 0.0f};
    Check("far away: in no camp", JinIn(camps, far, 20.0f) == -1);
    Check("far away: the nearest is the systemic one", Nearest(camps, far, &d) >= 0 && d > 960.0f);

    std::vector<Camp> sorted = camps;
    SortByDistance(&sorted, jin);
    Check("sorted: systemic first, story last", sorted.front().mission == systemic && sorted.back().mission == story);

    // A camp with no enemies (a friendly or story group) is never the one Jin is in.
    const float atStory[3] = {50000.0f, 50000.0f, 0.0f};
    std::vector<Camp> only = {*st};
    only[0].undefeated = 0;
    Check("no enemies, none undefeated: not a camp to be in", JinIn(only, atStory, 20.0f) == -1);
}

void TestClasses() {
    Check("Farmstead marker", ClassOf(kFarmstead, -1) == Class::MarkedCamp);
    Check("Warcamp mission kind with no marker", ClassOf(-1, kMsnkWarcamp) == Class::MarkedCamp);
    Check("Town", ClassOf(kTown, 0) == Class::Village);
    Check("MajorHub", ClassOf(kMajorHub, -1) == Class::Village);
    Check("Castle", ClassOf(kCastle, 0) == Class::Castle);
    Check("SystemicRepeatable", ClassOf(-1, kMsnkSystemicRepeatable) == Class::Systemic);
    Check("Gold", ClassOf(kMission, 0) == Class::Story);
    Check("SilverYuna", ClassOf(kMission, 14) == Class::SideTale);
    Check("Environment (kind 14's)", ClassOf(14, 29) == Class::Other);
    Check("unread", ClassOf(-1, -1) == Class::Other);
    Check("names", std::string(ClassName(Class::MarkedCamp)) == "marked-camp" &&
                       std::string(ClassName(Class::Systemic)) == "systemic");
}

void TestPlaces() {
    const float origin[3] = {0.0f, 0.0f, 0.0f};
    const float real[3] = {-149495.0f, -272949.0f, 3366.0f};
    Check("the origin is not a place", !RealPlace(origin));
    Check("Jin's place is", RealPlace(real));
    // An unplaced encounter at the origin does not drag the centre.
    std::vector<Group> g = {Roster(7, 20, 100, 100, 1, 1, 1), Encounter(7, 20, 0, 0, 1)};
    g[1].at[0] = g[1].at[1] = g[1].at[2] = 0.0f;
    const std::vector<Camp> c = Build(g, {});
    Check("origin points skipped", c.size() == 1 && c[0].placed && c[0].centre[0] == 10000.0f && c[0].radiusM == 0.0f);
    // No placed point: not placed, not a camp to be in, still listed.
    std::vector<Group> h = {Roster(9, 20, 0, 0, 1, 1, 1)};
    h[0].placed = false;
    const std::vector<Camp> c2 = Build(h, {});
    Check("unplaced camp listed", c2.size() == 1 && !c2[0].placed);
    Check("unplaced camp: Jin is not in it", JinIn(c2, real, 20.0f) == -1);
}

void TestLine() {
    std::vector<Group> g = {Roster(0xB4B18203E4C0BD4Bull, kMsnkRoadblock, 100, 0, 3, 2, 2)};
    std::vector<Marker> m = {Mark(0, 0xB4B18203E4C0BD4Bull, kRoadblock, 300, 0)};
    const std::vector<Camp> c = Build(g, m);
    const float jin[3] = {0.0f, 0.0f, 0.0f};
    const std::string line = Line(c[0], jin, "Roadblock", "Roadblock");
    Check("line: class and id", line.find("marked-camp 0xB4B18203E4C0BD4B (MSNK 22 Roadblock, Active)") == 0);
    Check("line: counts", line.find("1 rosters, 0 encounters, 2 of 3 undefeated (2 enemies, 0 allies)") != std::string::npos);
    Check("line: centre", line.find("centre (10000, 0, 10) radius 0 m, 100 m from Jin") != std::string::npos);
    Check("line: marker", line.find("marker Roadblock [Occupied] at (30000, 0, 0), 300 m from Jin, occupied 1") !=
                              std::string::npos);
    Check("count by class", CountByClass(c) == "1 marked-camp; 1 with enemies");
}

}  // namespace

int main() {
    TestBuild();
    TestClasses();
    TestPlaces();
    TestLine();
    std::printf("camps_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
