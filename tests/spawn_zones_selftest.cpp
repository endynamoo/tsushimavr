// Offline checks for spawn zones (src/game/SpawnZones.h, docs/SPAWN-ZONES.md): zones.txt, the
// kinds and the pools that take them, the marks, the automatic zones, the territory's say, the
// wake rule and the zones' states, the book and the lines.
//
//   build\bin\spawn_zones_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <set>
#include <string>
#include <vector>

#include "core/ShippedDefaults.h"
#include "game/SpawnZones.h"
#include "game/SystemicDump.h"

using namespace tsv::spawnzones;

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

void TestFile() {
    int bad = -1;
    Settings s = Parse("auto on", false, &bad);
    Check("file: no file is off", !s.on && bad == 0);
    s = Parse("", true, &bad);
    Check("file: an empty file: on, the defaults", s.on && s.autoZones && s.live == 3 && s.nearM == 60.0f &&
                                                       s.farM == 150.0f && s.spacingM == 40.0f && s.deadProxies &&
                                                       s.zones.empty() && bad == 0);
    s = Parse("off\nauto on", true, &bad);
    Check("file: off", !s.on && bad == 0);
    s = Parse(kShippedText, true, &bad);
    Check("file: the shipped text", s.on && s.autoZones && s.live == 3 && s.deadProxies && bad == 0);
    bool shipped = false;
    for (const tsv::shipped::Default& d : tsv::shipped::All()) {
        if (std::wcscmp(d.file, L"zones.txt") == 0) shipped = std::strcmp(d.text, kShippedText) == 0;
    }
    Check("file: shipped (ShippedDefaults.h), the same text", shipped);

    s = Parse("zone komoda_1 -762.9 -6035.4 30.4 40 patrol 1 20\n"
              "ZONE shrine_a -1732 -2902.3 19.3 25 OUTPOST\n"
              "zone beach_1 -1688.5 -2838.7 39.9  # just the place\n",
              true, &bad);
    Check("zones: three read", s.zones.size() == 3 && bad == 0);
    Check("zones: metres to cm", std::fabs(s.zones[0].at[0] + 76290.0f) < 1.0f && std::fabs(s.zones[0].at[2] - 3040.0f) < 1.0f);
    Check("zones: fields", s.zones[0].radiusM == 40.0f && s.zones[0].kind == Kind::Patrol && s.zones[0].respawnMin == 20 &&
                               s.zones[1].kind == Kind::Outpost && s.zones[1].radiusM == 25.0f);
    Check("zones: the defaults", s.zones[2].radiusM == 30.0f && s.zones[2].kind == Kind::Patrol &&
                                     s.zones[2].respawnMin == 20 && s.zones[2].source == Source::Hand);
    s = Parse("zone camp 100 200 10 50 dead 3 0 90", true, &bad);
    Check("zones: count 3 makes three groups", s.zones.size() == 3 && s.zones[1].name == "camp#2" &&
                                                   s.zones[2].name == "camp#3" && s.zones[0].kind == Kind::Dead &&
                                                   s.zones[0].respawnMin == 0 && s.zones[0].facingDeg == 90.0f);
    Check("zones: the groups apart by the radius",
          std::fabs(std::hypot(s.zones[1].at[0] - s.zones[0].at[0], s.zones[1].at[1] - s.zones[0].at[1]) - 5000.0f) < 1.0f);
    std::string first;
    s = Parse("zone a 1 2\nzone b 1 2 3 30 dragon\nzone c 1 2 3 2\nzone d 1 2 3 30 patrol 9\nlive 0\nlive 7\nwibble\n",
              true, &bad, &first);
    Check("zones: bad lines counted", s.zones.empty() && bad == 7 && first == "zone a 1 2");
    s = Parse("live 5 near 80 far 140 spacing 60 auto off dead_proxies off", true, &bad);
    Check("file: words", s.live == 5 && s.nearM == 80.0f && s.farM == 140.0f && s.spacingM == 60.0f && !s.autoZones &&
                             !s.deadProxies && bad == 0);
    s = Parse("near 30 far 300", true, &bad);
    Check("file: the ring stays within 60..150 m (the frame budget)", s.nearM == 60.0f && s.farM == 150.0f && bad == 1);
    s = Parse("near 100 far 105", true, &bad);
    Check("file: a ring too thin", s.nearM == 60.0f && bad == 1);
}

void TestKinds() {
    Kind k = Kind::Patrol;
    Check("kinds: names round trip", KindFromName("Hostage", &k) && k == Kind::Hostage && KindFromName("ronin", &k) &&
                                         k == Kind::Ronin && !KindFromName("ninja", &k));
    namespace sd = tsv::systemicdump;
    Check("kinds: the game's encounter kinds",
          std::strcmp(sd::EncounterKindName(EncounterOf(Kind::Patrol)), "MongolOnly") == 0 &&
              std::strcmp(sd::EncounterKindName(EncounterOf(Kind::Hostage)), "MongolWithHostage") == 0 &&
              std::strcmp(sd::EncounterKindName(EncounterOf(Kind::Outpost)), "MongolTertiary") == 0 &&
              std::strcmp(sd::EncounterKindName(EncounterOf(Kind::Oni)), "MongolOnly") == 0 &&
              std::strcmp(sd::EncounterKindName(EncounterOf(Kind::Dead)), "JapaneseDead") == 0 &&
              std::strcmp(sd::EncounterKindName(EncounterOf(Kind::Bandit)), "BanditOnly") == 0 &&
              std::strcmp(sd::EncounterKindName(EncounterOf(Kind::Ronin)), "RoninOnly") == 0 &&
              std::strcmp(sd::EncounterKindName(kJapaneseDead), "JapaneseDead") == 0);
    // Pool 1 (Japanese, MongolOnly, MongolWithHostage, BanditOnly, RoninOnly), pool 8 (the
    // tertiary kinds), pool 0 (the dead), a pool of animals (Predator, Prey).
    const uint32_t pool1 = (1u << 0) | (1u << 3) | (1u << 4) | (1u << 7) | (1u << 11);
    const uint32_t pool8 = (1u << 1) | (1u << 5);
    const uint32_t pool0 = 1u << 2;
    const uint32_t animals = (1u << 15) | (1u << 16);
    Check("pools: their own kinds", PoolTakes(Kind::Patrol, pool1, false) && PoolTakes(Kind::Ronin, pool1, false) &&
                                        PoolTakes(Kind::Outpost, pool8, false) && PoolTakes(Kind::Dead, pool0, false) &&
                                        !PoolTakes(Kind::Outpost, pool1, false) && !PoolTakes(Kind::Patrol, pool0, false));
    Check("pools: any pool of people after the wait", PoolTakes(Kind::Outpost, pool1, true) &&
                                                          PoolTakes(Kind::Patrol, pool0, true) &&
                                                          !PoolTakes(Kind::Patrol, animals, true));
    Check("pools: the dead only", DeadOnlyPool(pool0) && !DeadOnlyPool(pool1) && !DeadOnlyPool(0));
    Check("marks: the kind cycle", NextMarkKind(Kind::Patrol) == Kind::Outpost && NextMarkKind(Kind::Outpost) == Kind::Hostage &&
                                       NextMarkKind(Kind::Hostage) == Kind::Oni && NextMarkKind(Kind::Oni) == Kind::Dead &&
                                       NextMarkKind(Kind::Dead) == Kind::Patrol);
}

void TestMarks() {
    Check("marks: the first name", NextMarkName("auto on\n") == "mark_1");
    Check("marks: past the highest", NextMarkName("zone mark_3 1 2 3\nzone mark_12 1 2 3\nzone x 0 0 0\n") == "mark_13");
    const float at[3] = {-76290.0f, -603540.0f, 3040.0f};
    const std::string line = ZoneLine("mark_3", at, 30.0f, Kind::Patrol, 1, 20, 135.4f);
    Check("marks: the line", line == "zone mark_3 -762.9 -6035.4 30.4 30 patrol 1 20 135\n");
    int bad = -1;
    const Settings s = Parse(line, true, &bad);
    Check("marks: the line reads back", bad == 0 && s.zones.size() == 1 && s.zones[0].name == "mark_3" &&
                                            std::fabs(s.zones[0].at[1] - at[1]) < 10.0f && s.zones[0].facingDeg == 135.0f);
    const std::string text = "auto on\n" + line + "zone mark_4 1 2 3 30 patrol 1 20 0\n";
    const std::string cycled = WithKind(text, "mark_3", Kind::Outpost);
    Check("marks: the kind changed in place", Has(cycled, "zone mark_3 -762.9 -6035.4 30.4 30 outpost 1 20 135\n") &&
                                                  Has(cycled, "zone mark_4 1 2 3 30 patrol 1 20 0\n") &&
                                                  cycled.rfind("auto on\n", 0) == 0);
    Check("marks: an unknown name leaves the text", WithKind(text, "mark_9", Kind::Dead) == text);
    Check("marks: not a name's prefix", WithKind("zone xmark_3 1 2 3 30 patrol 1 20 0\n", "mark_3", Kind::Dead) ==
                                            "zone xmark_3 1 2 3 30 patrol 1 20 0\n");
}

Road Straight(int kind, float lengthM) {
    Road r;
    r.kind = kind;
    for (int i = 0; i <= 10; ++i) {
        r.points.push_back(lengthM * 100.0f * i / 10.0f);
        r.points.push_back(0.0f);
        r.points.push_back(500.0f);
    }
    return r;
}

void TestAuto() {
    AutoStats st;
    std::vector<Zone> z = AutoZones({}, {Straight(0, 2000.0f), Straight(1, 2000.0f)}, {}, &st);
    Check("auto: a 2 km primary road, one every 400 m", z.size() == 5 && st.roads == 1 && st.byKind[0] == 5);
    bool off = true, along = true;
    for (const Zone& x : z) {
        const float side = std::fabs(x.at[1]) / 100.0f;
        off = off && side >= 25.0f && side <= 40.0f && x.kind == Kind::Patrol && x.source == Source::Auto;
        along = along && x.at[0] > 0.0f && x.at[0] < 200000.0f;
    }
    Check("auto: 25..40 m off the road, patrols", off && along);
    Check("auto: the same every load", AutoZones({}, {Straight(0, 2000.0f)}, {}).at(2).name == z.at(2).name);
    Zone hand;
    hand.name = "mine";
    hand.at[0] = 60000.0f;  // beside the second road zone (600 m)
    hand.at[1] = 3000.0f;
    std::vector<Zone> z2 = AutoZones({}, {Straight(0, 2000.0f)}, {hand}, &st);
    Check("auto: kept clear of a marked zone", z2.size() == 4 && st.tooNear == 1);
    // The places.
    std::vector<Anchor> a(6);
    a[0].kind = 5;  // Warcamp
    a[0].at[0] = 500000.0f;
    a[1].kind = 0;  // Town
    a[1].at[0] = 1000000.0f;
    a[2].kind = 13;  // Swordsmith: none
    a[2].at[0] = 1500000.0f;
    a[3].kind = 26;  // Landmark: 1 in 4
    a[4].kind = 11;  // FoxShrine: 1 in 3
    a[3].at[1] = a[4].at[1] = 900000.0f;
    a[4].at[0] = 300000.0f;
    a[5].kind = 3;  // Farmstead
    a[5].at[0] = -500000.0f;
    z = AutoZones(a, {}, {}, &st);
    int outposts = 0, dead = 0, patrols = 0, hostages = 0;
    bool ring = true;
    for (const Zone& x : z) {
        outposts += x.kind == Kind::Outpost;
        dead += x.kind == Kind::Dead;
        patrols += x.kind == Kind::Patrol;
        hostages += x.kind == Kind::Hostage;
        if (std::fabs(x.at[1]) < 1.0f && x.at[0] == 500000.0f) ring = false;
    }
    Check("auto: camps get an outpost and the dead", outposts >= 2 && dead == 2);
    Check("auto: a town a patrol and a hostage scene", hostages >= 1 && patrols >= 1);
    Check("auto: round the place, not on it", ring && st.made == static_cast<int>(z.size()));
    std::set<std::string> names;
    for (const Zone& x : z) names.insert(x.name);
    Check("auto: names are unique", names.size() == z.size());
    // A big map: many anchors, the cap holds and every zone stays apart.
    std::vector<Anchor> many;
    for (int i = 0; i < 2000; ++i) {
        Anchor x;
        x.kind = i % 2 ? 4 : 0;
        x.at[0] = (i % 50) * 30000.0f;
        x.at[1] = (i / 50) * 30000.0f;
        many.push_back(x);
    }
    z = AutoZones(many, {}, {}, &st);
    bool apart = true;
    for (size_t i = 0; i < z.size(); ++i) {
        for (size_t j = i + 1; j < z.size(); ++j) {
            apart = apart && std::hypot(z[i].at[0] - z[j].at[0], z[i].at[1] - z[j].at[1]) >= kAutoApartM * 100.0f - 1.0f;
        }
    }
    Check("auto: at most kMostAuto, all apart", z.size() <= kMostAuto && apart && (st.capped > 0 || st.tooNear > 0));
}

void TestTerritory() {
    std::vector<PlaceIn> places(3);
    places[0].id = 0x11;  // freed
    places[0].state = 2;
    places[1].id = 0x22;  // occupied, fortify level 2
    places[1].at[0] = 1000000.0f;
    places[1].fort = 2;
    places[2].id = 0x33;  // raided, far
    places[2].at[0] = 3000000.0f;
    places[2].state = 3;
    const std::vector<Zone> pz = PlaceZones(places);
    Check("places: freed keeps one dead zone", pz.size() == 3 && pz[0].kind == Kind::Dead && pz[0].source == Source::Freed &&
                                                   pz[0].name == "freed_11" && pz[0].respawnMin == 0);
    Check("places: fortify level 2: two groups, the first Oni",
          pz[1].kind == Kind::Oni && pz[2].kind == Kind::Patrol && pz[1].name == "fort_22_1" && pz[2].source == Source::Fort);
    bool outside = true;
    for (size_t i = 1; i < pz.size(); ++i) {
        const float d = std::hypot(pz[i].at[0] - places[1].at[0], pz[i].at[1] - places[1].at[1]) / 100.0f;
        outside = outside && d >= 150.0f && d <= 250.0f;
    }
    Check("places: fortify groups outside the camp (150..250 m)", outside);
    Zone near;
    near.at[0] = 20000.0f;  // 200 m from the freed place
    const PlaceIn* why = nullptr;
    Check("places: a zone near a freed place sleeps", Dormant(near, places, &why) && why && why->id == 0x11);
    Zone dead = near;
    dead.kind = Kind::Dead;
    Check("places: the dead never sleep", !Dormant(dead, places));
    Zone far = near;
    far.at[0] = 1000000.0f;
    Check("places: near a held place it stays", !Dormant(far, places));
    places[2].at[0] = 30000.0f;  // the raided place beside the freed one
    Check("places: a raid wakes them", !Dormant(near, places));
    places[1].state = 2;
    places[1].fort = 0;
    Check("places: no fortify groups for a freed place", PlaceZones(places).size() == 2);
}

const Zone* FindZone(const std::vector<Zone>& z, const std::string& name) {
    for (const Zone& x : z) {
        if (x.name == name) return &x;
    }
    return nullptr;
}

void TestBattlefield() {
    Check("dead: groups from bodies", DeadGroupsFor(0) == 0 && DeadGroupsFor(-3) == 0 && DeadGroupsFor(1) == 1 &&
                                          DeadGroupsFor(5) == 1 && DeadGroupsFor(10) == 2 && DeadGroupsFor(12) == 3 &&
                                          DeadGroupsFor(25) == 5 && DeadGroupsFor(400) == 5);
    Check("dead: spots twice the groups", BattlefieldSpotCount(0) == 0 && BattlefieldSpotCount(2) == 4 &&
                                              BattlefieldSpotCount(5) == 10 && BattlefieldSpotCount(9) == 10);
    std::vector<PlaceIn> places(4);
    places[0].id = 0xA1;  // a stronghold
    places[0].at[0] = 500000.0f;
    places[0].at[1] = -200000.0f;
    places[0].at[2] = 4000.0f;
    places[0].fort = 3;
    places[1].id = 0xA2;  // level 2: no dead
    places[1].fort = 2;
    places[1].at[0] = 2000000.0f;
    places[2].id = 0xA3;  // freed, level 3 left in the book: no dead
    places[2].state = 2;
    places[2].fort = 3;
    places[2].at[1] = 2000000.0f;
    places[3].id = 0xA4;  // lost (the Mongols took it back) and level 3: dead
    places[3].state = 4;
    places[3].fort = 3;
    places[3].at[0] = -2000000.0f;
    Check("dead: none without `dead`", PlaceZones(places).size() == PlaceZones(places, 0).size());
    const std::vector<Zone> pz = PlaceZones(places, 2);
    int bf = 0, a1 = 0, a4 = 0;
    bool ok = true, ringOk = true, apart = true, named = true;
    for (const Zone& z : pz) {
        if (z.source != Source::Battlefield) continue;
        ++bf;
        a1 += z.owner == 0xA1;
        a4 += z.owner == 0xA4;
        ok = ok && z.kind == Kind::Dead && z.ownerWant == 2 && z.respawnMin == 0 && (z.owner == 0xA1 || z.owner == 0xA4);
        const PlaceIn& p = z.owner == 0xA1 ? places[0] : places[3];
        const float d = std::hypot(z.at[0] - p.at[0], z.at[1] - p.at[1]) / 100.0f;
        ringOk = ringOk && d >= kBfRingInM - 0.01f && d <= kBfRingOutM + 0.01f && z.at[2] == p.at[2];
        named = named && z.name.rfind(z.owner == 0xA1 ? "bf_A1_" : "bf_A4_", 0) == 0;
    }
    Check("dead: a stronghold's spots, held or lost, never level 2 or freed", bf == 8 && a1 == 4 && a4 == 4 && ok && named);
    Check("dead: the spots in the camp's area (30..60 m), at its height", ringOk);
    Check("dead: the same spots every load", pz.size() == PlaceZones(places, 2).size() &&
                                                 FindZone(pz, "bf_A1_1")->at[0] == FindZone(PlaceZones(places, 2), "bf_A1_1")->at[0]);
    // Apart over many places and every group count.
    for (uint64_t id = 1; id < 400; ++id) {
        for (int g = 1; g <= kDeadMostGroups; ++g) {
            PlaceIn p;
            p.id = id * 0x9E3779B97F4A7C15ull;
            p.fort = 3;
            std::vector<Zone> z;
            BattlefieldSpots(p, g, &z);
            if (static_cast<int>(z.size()) != BattlefieldSpotCount(g)) apart = false;
            for (size_t i = 0; i < z.size(); ++i) {
                for (size_t j = i + 1; j < z.size(); ++j) {
                    apart = apart && std::hypot(z[i].at[0] - z[j].at[0], z[i].at[1] - z[j].at[1]) >= kBfMinApartM * 100.0f;
                }
            }
        }
    }
    Check("dead: spots at least 12 m apart (400 places x 5 counts)", apart);
    const std::vector<DeadOwner> owners = DeadOwners(pz);
    Check("dead: owners for the batch lines", owners.size() == 2 && owners[0].id == 0xA1 && owners[0].groups == 2 &&
                                                  owners[0].spots == 4 && owners[1].id == 0xA4);
    places[0].fort = 2;  // the stronghold drops a level: its dead go from the list
    const std::vector<DeadOwner> after = DeadOwners(PlaceZones(places, 2));
    Check("dead: a level below 3 drops them", after.size() == 1 && after[0].id == 0xA4);
    places[3].state = 2;  // and the other freed
    Check("dead: freed drops them", DeadOwners(PlaceZones(places, 2)).empty());
    Settings s = Parse("", true, nullptr);
    Zone z;
    z.source = Source::Battlefield;
    Check("dead: they wake inside the camp, out of a wider view, at a smaller spacing",
          NearOf(z, s) == kBfNearM && ViewOf(z) > kViewHalfRad && SpacingOf(z, s) == kBfSpacingM &&
              WakeWhy(20.0f, true, false, s, NearOf(z, s)) == Why::Due && WakeWhy(10.0f, true, false, s, NearOf(z, s)) == Why::TooNear);
    const float eye[3] = {0, 0, 0}, side70[3] = {std::cos(1.22f) * 3000.0f, std::sin(1.22f) * 3000.0f, 0};
    Check("dead: 70 degrees off the head is in their view, not the others'", InView(side70, eye, 0.0f, ViewOf(z)) &&
                                                                                 !InView(side70, eye, 0.0f));
}

// A stronghold's two groups: the dead wake inside the camp, out of view, never more than its
// own count, past the zones' `live`, and come back when the game took them away.
void TestBattlefieldDirector() {
    Settings s = Parse("live 1", true, nullptr);
    std::vector<PlaceIn> places(1);
    places[0].id = 0xB1;
    places[0].fort = 3;
    std::vector<Zone> zones = PlaceZones(places, 2);  // 4 spots, 2 at once
    Zone patrol;
    patrol.name = "p";
    patrol.at[0] = -10000.0f;
    zones.push_back(patrol);
    Director d;
    d.SetZones(zones);
    std::vector<std::string> lines;
    const std::vector<bool> awake(zones.size(), false);
    const float jin[3] = {0, 0, 0};
    uint64_t now = 1000;
    int woken = 0;
    // The head's view not known: nothing wakes.
    d.Tick(s, awake, true, jin, false, jin, 0.0f, now, 0.0, &lines);
    Check("dead director: the view not known: none wakes", d.Waiting() < 0);
    // Spawn as many as wake, with the patrol live too (live 1): the dead pass the zones' cap.
    for (int k = 0; k < 60; ++k) {
        now += 250;
        const float yaw = 0.7f * static_cast<float>(k);  // the head turns round
        d.Tick(s, awake, true, jin, true, jin, yaw, now, 0.0, &lines);
        const int w = d.Waiting();
        if (w >= 0) {
            ++woken;
            d.Spawned(w, 0, 0x100 + w, "0x", now + 10, &lines);
        }
    }
    int bfLive = 0, patrolLive = 0;
    for (size_t i = 0; i < d.zones().size(); ++i) {
        if (d.runs()[i].phase != Phase::Live) continue;
        (d.zones()[i].source == Source::Battlefield ? bfLive : patrolLive) += 1;
    }
    Check("dead director: two of its four spots up, the patrol too (past `live 1`)",
          bfLive == 2 && patrolLive == 1 && d.OwnerLive(0xB1) == 2 && d.OwnerBusy(0xB1) == 2 && woken == 3);
    bool saidDead = false;
    for (const std::string& l : lines) saidDead = saidDead || (Has(l, "battlefield dead) woke") && Has(l, "dead pool"));
    Check("dead director: the wake line names the battlefield dead", saidDead);
    // The game takes one away (far): back to idle, not resting.
    int first = -1;
    for (size_t i = 0; i < d.zones().size(); ++i) {
        if (d.zones()[i].source == Source::Battlefield && d.runs()[i].phase == Phase::Live) {
            first = static_cast<int>(i);
            break;
        }
    }
    lines.clear();
    d.Gone(first, 170.0f, now + 5000, 0.0, &lines);
    Check("dead director: taken away, free again (never resting)", d.runs()[static_cast<size_t>(first)].phase == Phase::Idle &&
                                                                       lines.size() == 1 && Has(lines[0], "back when the onryō returns"));
    // Refused three times: rests 60 s, another spot gets its turn.
    lines.clear();
    now += 6000;
    d.Tick(s, awake, true, jin, true, jin, 0.0f, now, 0.0, &lines);
    int w = d.Waiting();
    if (w < 0) {  // the next idle one may be in view: look away from each until one wakes
        for (float yaw = 0.0f; yaw < 6.3f && w < 0; yaw += 0.5f) {
            now += 250;
            d.Tick(s, awake, true, jin, true, jin, yaw, now, 0.0, &lines);
            w = d.Waiting();
        }
    }
    Check("dead director: a free spot wakes again", w >= 0 && d.zones()[static_cast<size_t>(w)].source == Source::Battlefield);
    d.Refused(w, 4, now, &lines);
    d.Refused(w, 4, now, &lines);
    Check("dead director: two refusals keep it waiting", d.Waiting() == w);
    d.Refused(w, 4, now, &lines);
    Check("dead director: three refusals (off the path mesh) rest the spot", d.Waiting() < 0 &&
                                                                               d.runs()[static_cast<size_t>(w)].phase == Phase::Paused);
}

void TestWake() {
    Settings s = Parse("", true, nullptr);
    Check("wake: the ring", WakeWhy(59.0f, true, false, s) == Why::TooNear && WakeWhy(151.0f, true, false, s) == Why::TooFar &&
                                WakeWhy(100.0f, true, true, s) == Why::InView && WakeWhy(100.0f, false, false, s) == Why::NoView &&
                                WakeWhy(100.0f, true, false, s) == Why::Due);
    const float eye[3] = {0, 0, 0};
    const float ahead[3] = {10000.0f, 0, 0}, behind[3] = {-10000.0f, 0, 0}, side[3] = {0, 10000.0f, 0};
    Check("wake: the view", InView(ahead, eye, 0.0f) && !InView(behind, eye, 0.0f) && !InView(side, eye, 0.0f) &&
                                InView(side, eye, 1.5707963f));
    Check("refusals: named", Has(RefusalName(4), "path") && Has(RefusalName(7), "group") && Has(RefusalName(99), "refused"));
}

std::vector<Zone> ThreeZones() {
    std::vector<Zone> z(3);
    for (int i = 0; i < 3; ++i) {
        z[static_cast<size_t>(i)].name = "z" + std::to_string(i);
        z[static_cast<size_t>(i)].at[0] = -10000.0f * (i + 1);  // 100, 200, 300 m behind (west)
        z[static_cast<size_t>(i)].respawnMin = 20;
    }
    return z;
}

void TestDirector() {
    Settings s = Parse("live 2", true, nullptr);
    Director d;
    d.SetZones(ThreeZones());
    std::vector<std::string> lines;
    const float jin[3] = {0, 0, 0}, eye[3] = {0, 0, 0};
    const std::vector<bool> awake(3, false);
    uint64_t now = 1000;
    d.Tick(s, awake, true, jin, true, eye, 0.0f, now, 0.0, &lines);
    Check("director: the zone in the ring wakes", d.Waiting() == 0 && lines.size() == 1 && Has(lines[0], "z0 (patrol, marked) woke") &&
                                                       Has(lines[0], "100 m away, out of view"));
    lines.clear();
    d.Tick(s, awake, true, jin, true, eye, 3.14159f, now + 250, 0.0, &lines);  // the head turns to it
    Check("director: it sleeps when it comes into view", d.Waiting() < 0 && lines.size() == 1 && Has(lines[0], "sleeps") &&
                                                             Has(lines[0], "came into view"));
    lines.clear();
    d.Tick(s, awake, true, jin, true, eye, 0.0f, now + 500, 0.0, &lines);
    Check("director: woken again", d.Waiting() == 0);
    d.Refused(0, 4, now + 600, &lines);
    Check("director: one refusal keeps it waiting", d.Waiting() == 0 && d.Tally().refusals[4] == 1);
    d.Spawned(0, 1, 0x1234, "0x1234", now + 2600, &lines);
    Check("director: spawned", d.runs()[0].phase == Phase::Live && d.runs()[0].proxy == 0x1234 &&
                                   Has(lines.back(), "z0 (patrol, marked) spawned: pool 1, proxy 0x1234") &&
                                   Has(lines.back(), "2.1 s after it woke"));
    lines.clear();
    // z1 at 200 m is out of the ring; the onryō rides west 100 m: z1 at 100 m wakes, z0 is met.
    const float west[3] = {-10000.0f, 0, 0};
    d.Tick(s, awake, true, west, true, west, 0.0f, now + 3000, 10.0, &lines);
    Check("director: the next zone wakes, under the cap", d.Waiting() == 1 && d.runs()[0].met);
    d.Spawned(1, 1, 0x5678, "0x5678", now + 3500, &lines);
    lines.clear();
    // Cap 2 reached: z2 never wakes.
    const float far[3] = {-20000.0f, 7000.0f, 0};  // 70 m from z1: not met; z2 at 122 m
    d.Tick(s, awake, true, far, true, far, 0.0f, now + 4000, 20.0, &lines);
    Check("director: the live cap holds", d.Waiting() < 0 && d.Tally().live == 2);
    d.Gone(0, 120.0f, now + 5000, 30.0, &lines);
    Check("director: met and gone: cleared, resting", d.runs()[0].phase == Phase::Resting && d.runs()[0].timesCleared == 1 &&
                                                          d.runs()[0].restUntilS == 30.0 + 20 * 60.0 &&
                                                          Has(lines.back(), "cleared") && Has(lines.back(), "respawn in 20 min"));
    d.Gone(1, 160.0f, now + 5000, 30.0, &lines);
    Check("director: never met: taken away, free again", d.runs()[1].phase == Phase::Idle && d.runs()[1].timesCleared == 0 &&
                                                             Has(lines.back(), "took its group away"));
    lines.clear();
    d.Tick(s, awake, true, jin, true, eye, 0.0f, now + 6000, 30.0 + 20 * 60.0, &lines);
    Check("director: rested after the respawn time", d.runs()[0].phase != Phase::Resting);
    // The territory: dormant zones neither wake nor wait.
    std::vector<bool> asleep(3, true);
    lines.clear();
    d.Tick(s, asleep, true, jin, true, eye, 0.0f, now + 7000, 40.0, &lines);
    Check("director: dormant", d.Tally().dormant == 3 && d.Waiting() < 0 && Has(lines.front(), "dormant: its place is freed"));
    d.Tick(s, awake, true, jin, true, eye, 0.0f, now + 7500, 40.0, &lines);
    Check("director: awake again", d.Tally().dormant == 0);
    // Refused ten times: paused, then ready.
    Director e;
    e.SetZones(ThreeZones());
    lines.clear();
    e.Tick(s, awake, true, jin, true, eye, 0.0f, now, 0.0, &lines);
    for (int i = 0; i < kMostRefusals; ++i) e.Refused(0, 7, now + 100, &lines);
    Check("director: refused ten times: paused", e.runs()[0].phase == Phase::Paused && Has(lines.back(), "refused its spot 10 times"));
    e.Tick(s, awake, true, jin, true, eye, 3.14159f, now + 100 + kPauseMs, 0.0, &lines);
    Check("director: the pause ends", e.runs()[0].phase == Phase::Idle);
    // No pool for 60 s: paused; no proxy: paused.
    e.Tick(s, awake, true, jin, true, eye, 0.0f, now + 200 + kPauseMs, 0.0, &lines);
    const uint64_t woke = now + 200 + kPauseMs;
    Check("director: the fallback after 20 s", e.Waiting() == 0 && !e.WaitedPast(0, woke + 1000, kFallbackMs) &&
                                                   e.WaitedPast(0, woke + kFallbackMs, kFallbackMs));
    e.Tick(s, awake, true, jin, true, eye, 0.0f, woke + kWaitMs, 0.0, &lines);
    Check("director: no pool in 60 s: paused", e.runs()[0].phase == Phase::Paused && Has(lines.back(), "no pool took it"));
    // A respawn of 0: back at the next load.
    std::vector<Zone> zs = ThreeZones();
    zs[0].respawnMin = 0;
    Director f;
    f.SetZones(zs);
    f.Tick(s, awake, true, jin, true, eye, 0.0f, now, 0.0, &lines);
    f.Spawned(0, 0, 1, "0x1", now, &lines);
    const float onZ0[3] = {-10000.0f, 0, 0};
    f.Tick(s, awake, true, onZ0, true, onZ0, 0.0f, now + 10, 0.0, &lines);  // standing on it: met
    f.Gone(0, 0.0f, now + 20, 5.0, &lines);
    Check("director: respawn 0: until the next load", f.runs()[0].phase == Phase::Resting && f.runs()[0].restUntilS == kNextLoad &&
                                                          Has(lines.back(), "back at the next load"));
    f.Tick(s, awake, true, jin, true, eye, 0.0f, now + 1000000, 1e9, &lines);
    Check("director: not before it", f.runs()[0].phase == Phase::Resting);
    f.NewWorld(&lines);
    Check("director: a load ends the rest", f.runs()[0].phase == Phase::Idle);
    // NotMade: paused.
    f.Tick(s, awake, true, jin, true, eye, 0.0f, now, 0.0, &lines);
    f.Spawned(0, 0, 1, "0x1", now, &lines);
    f.NotMade(0, now + 3000, &lines);
    Check("director: not instantiated: paused", f.runs()[0].phase == Phase::Paused && Has(lines.back(), "did not instantiate"));
    // SetZones keeps a zone's state by name.
    std::vector<Zone> reordered = {zs[2], zs[1], zs[0]};
    f.SetZones(reordered);
    Check("director: states kept by name", f.runs()[2].phase == Phase::Paused && f.Find("z0") == 2);
    // Off: nothing wakes.
    Settings offS = Parse("off", true, nullptr);
    Director g;
    g.SetZones(ThreeZones());
    g.Tick(offS, awake, true, jin, true, eye, 0.0f, now, 0.0, &lines);
    Check("director: off wakes nothing", g.Waiting() < 0);
    g.Tick(s, awake, true, jin, false, eye, 0.0f, now, 0.0, &lines);
    Check("director: the view not known wakes nothing", g.Waiting() < 0);
}

void TestBook() {
    Director d;
    std::vector<Zone> z = ThreeZones();
    d.SetZones(z);
    std::vector<std::string> lines;
    Settings s = Parse("", true, nullptr);
    const float jin[3] = {0, 0, 0};
    const std::vector<bool> awake(3, false);
    d.Tick(s, awake, true, jin, true, jin, 0.0f, 1000, 0.0, &lines);
    d.Spawned(0, 1, 7, "0x7", 1000, &lines);
    const float on[3] = {-10000.0f, 0, 0};
    d.Tick(s, awake, true, on, true, on, 0.0f, 1100, 0.0, &lines);
    d.Gone(0, 0.0f, 1200, 100.0, &lines);
    const std::string text = SaveBook(100.0, d);
    Check("book: the text", text == "zones 1\nplay 100\nz0 1 1300\n");
    double play = 0.0;
    std::vector<BookEntry> e;
    int bad = -1;
    Check("book: reads back", LoadBook(text + "junk\n", &play, &e, &bad) && play == 100.0 && e.size() == 1 && e[0].name == "z0" &&
                                  e[0].timesCleared == 1 && e[0].restUntilS == 1300.0 && bad == 1);
    Check("book: not a book", !LoadBook("territory 2\n", &play, &e));
    Director fresh;
    fresh.SetZones(z);
    fresh.Restore("z0", 1, 1300.0);
    fresh.Restore("gone", 5, 10.0);
    Check("book: restored", fresh.runs()[0].phase == Phase::Resting && fresh.runs()[0].timesCleared == 1 &&
                                fresh.runs()[0].restUntilS == 1300.0);
    Check("book: until the next load", LoadBook("zones 1\nplay 5\nz1 2 -1\n", &play, &e) && e[0].restUntilS == kNextLoad);
}

void TestLines() {
    Counts c;
    c.live = 2;
    c.waiting = 1;
    c.cleared = 4;
    c.refusals[4] = 2;
    c.refusals[7] = 1;
    c.inView = 3;
    c.deadSwaps = 5;
    const std::string line = SummaryLine(312, 288, 6, c, 3, true);
    Check("summary: the line", Has(line, "zones: 312 zones (288 auto, 6 from the book's places), 2 live of 3, 1 waiting") &&
                                   Has(line, "cleared 4") && Has(line, "in view 3") && Has(line, "spot 3 (nav 2, spacing 1") &&
                                   Has(line, "dead proxies swapped 5"));
    Check("summary: off", Has(SummaryLine(0, 0, 0, Counts{}, 3, false), "(OFF)"));
}

}  // namespace

// The open world's words and pools (docs/WORLD-SPAWNS.md, 2026-12-18).
void TestWorld() {
    int bad = 0;
    Settings s = Parse("", true, &bad);
    Check("world: the defaults with no word", s.viewHalfDeg == 100.0f && s.viewLos && s.viewNearM == 10.0f &&
                                                  s.roadsPct == 75 && s.roadSteer && s.animals == 3 && s.mongols == 3 &&
                                                  bad == 0);
    s = Parse(kShippedText, true, &bad);
    Check("world: the shipped words", s.viewHalfDeg == 100.0f && s.viewLos && s.viewNearM == 10.0f && s.roadsPct == 75 &&
                                          s.roadSteer && s.animals == 3 && s.mongols == 3 && bad == 0);
    s = Parse("view 120\nview_los off\nview_near 20\nroads 50\nroad_steer off\nanimals 2\nmongols 2\n", true, &bad);
    Check("world: the words read", s.viewHalfDeg == 120.0f && !s.viewLos && s.viewNearM == 20.0f && s.roadsPct == 50 &&
                                       !s.roadSteer && s.animals == 2 && s.mongols == 2 && bad == 0);
    s = Parse("view off\nroads off\nanimals off\nmongols off\n", true, &bad);
    Check("world: off forms", s.viewHalfDeg == 0.0f && s.roadsPct == 0 && s.animals == 0 && s.mongols == 1 && bad == 0);
    s = Parse("view 30\n", true, &bad);
    Check("world: view under 45 not understood", bad == 1 && s.viewHalfDeg == 100.0f);
    s = Parse("view 171\nroads 101\nanimals 13\nmongols 5\nview_near 61\n", true, &bad);
    Check("world: out of bounds not understood", bad == 5 && s.viewHalfDeg == 100.0f && s.roadsPct == 75 && s.animals == 3 &&
                                                     s.mongols == 3 && s.viewNearM == 10.0f);
    // The pools.
    const uint32_t people = (1u << 0) | (1u << 3) | (1u << 4) | (1u << 7) | (1u << 11);
    Check("world: animal pools", AnimalPool(1u << kEncPrey) && AnimalPool(1u << kEncPredator) &&
                                     AnimalPool((1u << kEncPrey) | (1u << kEncPredator)) && !AnimalPool(0) &&
                                     !AnimalPool(people | (1u << kEncPrey)) && !AnimalPool(1u << 17));
    Check("world: people pools", PeoplePool(people) && PeoplePool(people | (1u << kEncPrey)) && !PeoplePool(1u << kEncPrey));
    Check("world: mongols 3: 150 m to 50 m", MongolSpacing(15000.0f, 3) == 5000.0f);
    Check("world: never under 30 m, never over the game's", MongolSpacing(6000.0f, 3) == 3000.0f &&
                                                                MongolSpacing(10.0f, 3) == 10.0f &&
                                                                MongolSpacing(15000.0f, 1) == 15000.0f);
    int acc = 0, made = 0;
    for (int i = 0; i < 100; ++i) made += RoadSwapDue(75, &acc) ? 1 : 0;
    Check("world: roads 75: 75 of 100 draws", made == 75);
    acc = 0;
    made = 0;
    for (int i = 0; i < 10; ++i) made += RoadSwapDue(0, &acc) ? 1 : 0;
    Check("world: roads off: none", made == 0 && !RoadSwapDue(100, nullptr));
    const std::vector<std::pair<float, float>> freed = {{100000.0f, 0.0f}};
    const float nearIt[3] = {140000.0f, 0.0f, 0.0f}, farIt[3] = {160000.0f, 0.0f, 0.0f};
    Check("world: near a freed place (500 m)", NearFreed(nearIt, freed) && !NearFreed(farIt, freed) &&
                                                   !NearFreed(nearIt, {}));
    Zone z;
    z.source = Source::Auto;
    Check("world: the rule widens a zone's view", ViewOf(z, 100.0f) > 1.7f && ViewOf(z, 0.0f) == kViewHalfRad &&
                                                      ViewOf(z) == kViewHalfRad);
    Check("world: the rule's refusal has a name", std::strstr(RefusalName(kRefusedInView), "view") != nullptr &&
                                                      kRefusedInView < kRefusalKinds);
}

int main() {
    TestWorld();
    TestFile();
    TestKinds();
    TestMarks();
    TestAuto();
    TestTerritory();
    TestWake();
    TestBattlefield();
    TestBattlefieldDirector();
    TestDirector();
    TestBook();
    TestLines();
    std::printf("spawn_zones_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
