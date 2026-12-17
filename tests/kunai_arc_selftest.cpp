// Offline checks for the kunai's arc, count and recovery (src/game/KunaiArc.h): the nearest enemy
// in the cone, an arc that leaves along the throw and ends in him (also as he moves), the count's
// cap and the worn models, thrown or dropped by the let-go's speed, and the kunai lying in the
// world taken back.
//   build\bin\kunai_arc_selftest.exe

#include <cmath>
#include <cstdio>

#include "game/KunaiArc.h"

namespace ka = tsv::kunai;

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

bool Near(float a, float b, float tolerance) { return std::fabs(a - b) <= tolerance; }

// A chest `m` metres away, `deg` degrees left of +X, 130 cm up.
void Chest(float m, float deg, float out[3]) {
    out[0] = m * 100.0f * std::cos(deg * ka::kDegree);
    out[1] = m * 100.0f * std::sin(deg * ka::kDegree);
    out[2] = 130.0f;
}

void TestParse() {
    const ka::Config d = ka::Parse("12 1.2 0 1 14");
    Check("parse: defaults", d.assist == 1.0f && d.most == 5 && d.speed == 0.0f &&
                                 d.rangeCm == 2500.0f && d.coneDeg == 90.0f);
    const ka::Config c = ka::Parse("12 1.2\nkunai_assist 0.5 kunai_most 3 kunai_speed 60 "
                                   "kunai_range 15 kunai_cone 45 kunai_recover 2 kunai_hand 30");
    Check("parse: words", c.assist == 0.5f && c.most == 3 && c.speed == 6000.0f &&
                              c.rangeCm == 1500.0f && c.coneDeg == 45.0f && c.recoverCm == 200.0f &&
                              c.handCm == 30.0f);
    const ka::Config bad = ka::Parse("kunai_assist 2 kunai_most 9 kunai_speed 5 xkunai_cone 30");
    Check("parse: out of range keeps the default",
          bad.assist == 1.0f && bad.most == 5 && bad.speed == 0.0f && bad.coneDeg == 90.0f);
    Check("model: the mod's own by default", d.ownModel && c.ownModel);
    Check("model: the file's with kunai_model game", !ka::Parse("kunai_model game").ownModel &&
                                                       !ka::Parse("12 1.2\nkunai_model=game\n").ownModel);
    Check("model: own, or anything else, is the mod's", ka::Parse("kunai_model own").ownModel &&
                                                           ka::Parse("kunai_model games").ownModel &&
                                                           ka::Parse("xkunai_model game").ownModel);
    const char* why = nullptr;
    Check("speed: the words' first", ka::LaunchSpeed(c, 4000.0f, &why) == 6000.0f);
    Check("speed: the game's arrow", ka::LaunchSpeed(d, 4000.0f, &why) == 4000.0f);
    Check("speed: the default", ka::LaunchSpeed(d, 0.0f, &why) == ka::kArrowSpeedCm);
}

void TestDecide() {
    Check("decide: fast throws", ka::Decide(3.0f, 1.2f) == ka::Release::Throw);
    Check("decide: at the line throws", ka::Decide(1.2f, 1.2f) == ka::Release::Throw);
    Check("decide: slow drops", ka::Decide(0.4f, 1.2f) == ka::Release::Drop);
    Check("decide: no speed drops", ka::Decide(NAN, 1.2f) == ka::Release::Drop);
}

void TestPick() {
    const float from[3] = {0.0f, 0.0f, 150.0f};
    const float dir[3] = {1.0f, 0.0f, 0.0f};
    float chests[5][3];
    Chest(12.0f, 10.0f, chests[0]);   // in front, far
    Chest(6.0f, 60.0f, chests[1]);    // nearer, well to the side but in the 90 deg cone
    Chest(3.0f, 150.0f, chests[2]);   // nearest, behind: not taken
    Chest(30.0f, 0.0f, chests[3]);    // out of range
    Chest(8.0f, -20.0f, chests[4]);
    const ka::Pick p = ka::PickTarget(from, dir, chests, 5, 2500.0f, 90.0f);
    Check("pick: the nearest in the cone", p.index == 1);
    Check("pick: counts", p.inRange == 4 && p.inCone == 3);
    Check("pick: its angle", p.offDeg > 50.0f && p.offDeg < 65.0f);
    const ka::Pick narrow = ka::PickTarget(from, dir, chests, 5, 2500.0f, 30.0f);
    Check("pick: a narrow cone takes the nearest within it", narrow.index == 4);
    const ka::Pick none = ka::PickTarget(from, dir, chests + 2, 1, 2500.0f, 90.0f);
    Check("pick: none in front", none.index < 0);
    Check("pick: no line", ka::PickTarget(from, from, chests, 0, 2500.0f, 90.0f).index < 0);
}

// Flies the arc in 90 Hz steps with gravity, as the game would between two steers. Returns the
// closest it came to the (moving) chest; `first` gets the first step's direction.
float Fly(const ka::Arc& arc, float chest[3], const float chestMove[3], float first[3],
          float* farthestOff) {
    float at[3] = {arc.p0[0], arc.p0[1], arc.p0[2]};
    const float dt = 1.0f / 90.0f;
    float closest = 1.0e9f;
    if (farthestOff) *farthestOff = 0.0f;
    for (int i = 0; i < 400; ++i) {
        const float t = static_cast<float>(i) * dt;
        float v[3];
        ka::Steer(arc, chest, t, dt, at, v);
        if (i == 0) {
            ka::Unit(v, first);
        }
        v[2] -= 980.0f * dt;  // the game's gravity in this frame
        const float was[3] = {at[0], at[1], at[2]};
        for (int k = 0; k < 3; ++k) {
            at[k] += v[k] * dt;
            chest[k] += chestMove[k] * dt;
        }
        // The nearest point of this frame's sweep (the game's hit is swept too).
        const float seg[3] = {at[0] - was[0], at[1] - was[1], at[2] - was[2]};
        const float to[3] = {chest[0] - was[0], chest[1] - was[1], chest[2] - was[2]};
        const float len2 = ka::Dot(seg, seg);
        float u = len2 > 1e-6f ? ka::Dot(to, seg) / len2 : 0.0f;
        u = u < 0.0f ? 0.0f : (u > 1.0f ? 1.0f : u);
        const float onSeg[3] = {was[0] + seg[0] * u, was[1] + seg[1] * u, was[2] + seg[2] * u};
        const float d = ka::Dist(onSeg, chest);
        if (d < closest) closest = d;
        if (farthestOff) {
            const float off = std::fabs(at[1]);
            if (off > *farthestOff) *farthestOff = off;
        }
        if (d < 20.0f) break;
    }
    return closest;
}

void TestArc() {
    const float from[3] = {0.0f, 0.0f, 150.0f};
    // Thrown straight ahead, the enemy 40 deg to the left, 10 m.
    const float dir[3] = {1.0f, 0.0f, 0.0f};
    float chest[3];
    Chest(10.0f, 40.0f, chest);
    ka::Arc arc;
    Check("arc: made", ka::MakeArc(from, dir, chest, 5500.0f, 1.0f, &arc) && arc.aimed);
    Check("arc: its time", arc.seconds > 0.15f && arc.seconds < 0.4f);
    float end[3];
    ka::EndOf(arc, chest, end);
    Check("arc: full assist ends on the chest", ka::Dist(end, chest) < 0.01f);
    Check("arc: it bends visibly", ka::Bow(arc, end) > 50.0f);
    float first[3], live[3] = {chest[0], chest[1], chest[2]};
    const float still[3] = {0.0f, 0.0f, 0.0f};
    const float closest = Fly(arc, live, still, first, nullptr);
    Check("arc: ends in the enemy", closest < 25.0f);
    Check("arc: leaves along the throw", first[0] > 0.9f);
    // He runs sideways at 5 m/s: the arc follows him.
    float runner[3];
    Chest(10.0f, 40.0f, runner);
    const float run[3] = {0.0f, 500.0f, 0.0f};
    ka::Arc arc2;
    ka::MakeArc(from, dir, runner, 5500.0f, 1.0f, &arc2);
    Check("arc: follows a running enemy", Fly(arc2, runner, run, first, nullptr) < 25.0f);
    // Thrown 85 deg off: still ends in him, and the curve is wide.
    const float side[3] = {0.0f, -1.0f, 0.0f};
    Chest(8.0f, 0.0f, chest);
    ka::Arc wide;
    ka::MakeArc(from, side, chest, 5500.0f, 1.0f, &wide);
    float liveWide[3] = {chest[0], chest[1], chest[2]}, off = 0.0f;
    Check("arc: a throw well off still ends in him", Fly(wide, liveWide, still, first, &off) < 25.0f);
    Check("arc: ... leaving along the throw", first[1] < -0.9f);
    Check("arc: ... a wide curve", off > 100.0f);
    // No assist: straight along the throw, never toward him.
    ka::Arc plain;
    Chest(10.0f, 40.0f, chest);
    ka::MakeArc(from, dir, chest, 5500.0f, 0.0f, &plain);
    float livePlain[3] = {chest[0], chest[1], chest[2]};
    Check("arc: no assist misses him", Fly(plain, livePlain, still, first, &off) > 300.0f);
    Check("arc: ... and flies straight", off < 5.0f);
    // No enemy: straight.
    ka::Arc none;
    Check("arc: none made", ka::MakeArc(from, dir, nullptr, 5500.0f, 1.0f, &none) && !none.aimed);
    float v[3];
    ka::Steer(none, nullptr, 0.0f, 1.0f / 90.0f, from, v);
    Check("arc: none goes straight at its speed", v[0] > 5000.0f && Near(v[1], 0.0f, 1.0f));
    Check("arc: no speed is no arc", !ka::MakeArc(from, dir, chest, 0.0f, 1.0f, &none));
}

// 7. The owner, 2026-12-16: "Kunai need the OPPOSITE rotating math - it feels like it rolls away
// from me naturally". The game points a flying kunai along its flight; the arc it is steered on
// must only ever turn its point forward and down, never up or back toward the thrower.
float Pitch(const float v[3]) { return std::atan2(v[2], std::sqrt(v[0] * v[0] + v[1] * v[1])); }

void TestOverTheTop() {
    const float from[3] = {0.0f, 0.0f, 150.0f};
    const float level[3] = {1.0f, 0.0f, 0.0f};
    // An enemy on a rock 2 m above, 15 m ahead (bout 358's volleys were thrown about level).
    float chest[3] = {1500.0f, 0.0f, 330.0f};
    ka::Arc arc;
    Check("over: made", ka::MakeArc(from, level, chest, 5500.0f, 1.0f, &arc) && arc.aimed);
    float end[3];
    ka::EndOf(arc, chest, end);
    // Its middle is over the line from the hand to him, by about gravity's drop over the flight.
    float mid[3];
    ka::Bezier(arc.p0, arc.p1, end, 0.5f, mid);
    const float chordMid = 0.5f * (from[2] + end[2]);
    Check("over: its middle above the line to him", mid[2] >= chordMid + 0.5f * ka::Lift(0.25f) - 0.01f);
    // Its way only turns down from start to end (the point rolls forward, away from the thrower).
    float lastPitch = 10.0f;
    bool down = true;
    for (int i = 0; i <= 20; ++i) {
        float way[3];
        ka::WayAt(arc.p0, arc.p1, end, static_cast<float>(i) / 20.0f, way);
        const float pitch = Pitch(way);
        down = down && pitch <= lastPitch + 1e-5f;
        lastPitch = pitch;
    }
    Check("over: its point only turns down along the arc", down);
    float wayStart[3], wayEnd[3];
    ka::WayAt(arc.p0, arc.p1, end, 0.0f, wayStart);
    ka::WayAt(arc.p0, arc.p1, end, 1.0f, wayEnd);
    Check("over: it leaves rising and comes down into him", Pitch(wayStart) > 0.05f && Pitch(wayEnd) < Pitch(wayStart));
    float first[3], live[3] = {chest[0], chest[1], chest[2]};
    const float still[3] = {0.0f, 0.0f, 0.0f};
    Check("over: still ends in him", Fly(arc, live, still, first, nullptr) < 25.0f);
    // Before: the control point along the level throw, below the line to him: the arc bent up.
    float before[3] = {from[0] + 750.0f, from[1], from[2]};
    float beforeStart[3], beforeEnd[3];
    ka::WayAt(from, before, end, 0.0f, beforeStart);
    ka::WayAt(from, before, end, 1.0f, beforeEnd);
    Check("over: (the old arc turned its point up)", Pitch(beforeEnd) > Pitch(beforeStart));
    // A throw already lobbed high keeps its own arc (higher than the least).
    const float lob[3] = {0.8f, 0.0f, 0.6f};
    ka::Arc high;
    ka::MakeArc(from, lob, chest, 5500.0f, 1.0f, &high);
    Check("over: a lob keeps its height", Near(high.p1[2], from[2] + 0.6f * 0.5f * ka::Dist(chest, from), 0.5f));
    // Across the line (a throw to his side) the bend stays: only the height changes.
    Check("over: its side kept", Near(arc.p1[1], 0.0f, 1e-3f));
}

void TestNoTurnBack() {
    const float from[3] = {0.0f, 0.0f, 150.0f};
    const float dir[3] = {1.0f, 0.0f, 0.0f};
    float chest[3];
    Chest(10.0f, 20.0f, chest);
    ka::Arc arc;
    ka::MakeArc(from, dir, chest, 5500.0f, 1.0f, &arc);
    float end[3];
    ka::EndOf(arc, chest, end);
    float lastWay[3] = {end[0] - arc.p1[0], end[1] - arc.p1[1], end[2] - arc.p1[2]};
    float lastUnit[3];
    ka::Unit(lastWay, lastUnit);
    // Past the end by 80 cm (one 60 Hz update at 55 m/s goes 92 cm): on along its way, not back.
    float past[3];
    for (int k = 0; k < 3; ++k) past[k] = end[k] + lastUnit[k] * 80.0f;
    float v[3];
    ka::Steer(arc, chest, arc.seconds + 0.02f, 1.0f / 60.0f, past, v);
    Check("past the end: on along its way", ka::Dot(v, lastUnit) > 0.9f * arc.speed);
    // Just short of it: still into it.
    float short_[3];
    for (int k = 0; k < 3; ++k) short_[k] = end[k] - lastUnit[k] * 40.0f;
    ka::Steer(arc, chest, arc.seconds + 0.01f, 1.0f / 60.0f, short_, v);
    float to[3] = {end[0] - short_[0], end[1] - short_[1], end[2] - short_[2]}, toUnit[3];
    ka::Unit(to, toUnit);
    Check("short of the end: into it", ka::Dot(v, toUnit) > 0.99f * arc.speed);
    // Mid-flight, ahead of its place on the curve (a slow update): never back along it.
    float ahead[3];
    ka::Bezier(arc.p0, arc.p1, end, 0.7f, ahead);
    ka::Steer(arc, chest, 0.0f, 1.0f / 90.0f, ahead, v);
    float way[3];
    ka::WayAt(arc.p0, arc.p1, end, 1.0f / 90.0f / arc.seconds, way);
    Check("ahead of its place: never back", ka::Dot(v, way) > 0.0f);
}

void TestCount() {
    Check("count: capped", ka::CapCount(7, 5) == 5 && ka::CapCount(5, 5) == 5 &&
                               ka::CapCount(3, 5) == 3 && ka::CapCount(-1, 5) == -1);
    Check("worn: one per kunai", ka::WornShown(3, 5, false) == 3);
    Check("worn: never over the most", ka::WornShown(8, 5, false) == 5);
    Check("worn: less the one in the hand", ka::WornShown(3, 5, true) == 2);
    Check("worn: none", ka::WornShown(0, 5, false) == 0 && ka::WornShown(1, 5, true) == 0);
    Check("worn: not known shows one", ka::WornShown(-1, 5, false) == 1);
    // The worn row (bout 366): one fewer per kunai taken, back as they are put back.
    Check("row: none held", ka::WornRow(5, 5, 0) == 5);
    Check("row: one fewer per take", ka::WornRow(5, 5, 1) == 4 && ka::WornRow(5, 5, 2) == 3 &&
                                         ka::WornRow(5, 5, 3) == 2);
    Check("row: never under none", ka::WornRow(2, 5, 3) == 0);
    Check("row: capped at the most", ka::WornRow(8, 5, 1) == 4);
    Check("row: not known (infinite, none left) shows the most less those held", ka::WornRow(-1, 5, 2) == 3);
    float a0, l0, a4, l4, a2, l2;
    ka::WornOffset(0, 5, &a0, &l0);
    ka::WornOffset(2, 5, &a2, &l2);
    ka::WornOffset(4, 5, &a4, &l4);
    Check("worn: the middle on the place", Near(a2, 0.0f, 1e-4f) && Near(l2, 0.0f, 1e-4f));
    Check("worn: side by side", Near(a4 - a0, 4.0f * ka::kWornSpacing, 1e-4f));
    Check("take: under the most", ka::CanTake(4, 5) && !ka::CanTake(5, 5) && ka::CanTake(-1, 5));
    // Thrown, picked up, recovered, restocked: the shown count follows the count each time.
    int count = 3;
    count -= 1;  // thrown
    Check("count: after a throw", ka::WornShown(count, 5, false) == 2);
    count = ka::CapCount(count + 1, 5);  // recovered
    Check("count: after a recovery", ka::WornShown(count, 5, false) == 3);
    count = ka::CapCount(count + 4, 5);  // restocked past the cap
    Check("count: a restock is capped", count == 5 && ka::WornShown(count, 5, false) == 5);
}

void TestField() {
    ka::Config c;
    ka::Field field;
    const float feet[3] = {0.0f, 0.0f, 0.0f};
    const float* noHands[2] = {nullptr, nullptr};
    // Dropped at the feet: not taken by standing there, taken by hand.
    const float ground[3] = {30.0f, 10.0f, 0.0f};
    field.AddGround(ground);
    Check("field: one", field.Count() == 1);
    Check("field: a drop at the feet is not walked over at once",
          ka::TakeNow(c, field.at(0), feet, noHands, false) == ka::Take::None);
    const float hand[3] = {35.0f, 12.0f, 15.0f};
    const float* hands[2] = {nullptr, hand};
    Check("field: a grip near it takes it", ka::TakeNow(c, field.at(0), feet, hands, false) == ka::Take::Hand);
    const float farHand[3] = {100.0f, 100.0f, 100.0f};
    const float* farHands[2] = {farHand, nullptr};
    Check("field: a grip far does not", ka::TakeNow(c, field.at(0), feet, farHands, false) == ka::Take::None);
    // Walk away 3 m and back: taken.
    const float away[3] = {330.0f, 0.0f, 0.0f};
    field.Arm(away);
    Check("field: armed", field.at(0).armed);
    Check("field: walked over once armed", ka::TakeNow(c, field.at(0), feet, noHands, false) == ka::Take::Walked);
    field.Remove(0);
    Check("field: removed", field.Count() == 0);
    // In an enemy: not while he stands, then by walking near once he is down.
    const float body[3] = {500.0f, 0.0f, 0.0f};
    field.AddOnBody(0x1234, body);
    int i = -1;
    for (int k = 0; k < ka::Field::kMost; ++k) {
        if (field.at(k).used) i = k;
    }
    const float near[3] = {420.0f, 30.0f, 0.0f};
    Check("field: not from a standing enemy", ka::TakeNow(c, field.at(i), near, noHands, false) == ka::Take::None);
    Check("field: from a downed one, walking near", ka::TakeNow(c, field.at(i), near, noHands, true) == ka::Take::Walked);
    Check("field: not from too far", ka::TakeNow(c, field.at(i), feet, noHands, true) == ka::Take::None);
    const float bodyHand[3] = {460.0f, 20.0f, 60.0f};
    const float* bodyHands[2] = {bodyHand, nullptr};
    Check("field: by hand at the body", ka::TakeNow(c, field.at(i), feet, bodyHands, true) == ka::Take::Hand);
    // The body removed: the kunai lies there, walked over.
    Check("field: a body gone leaves its kunai", field.BodyGone(0x1234) == 1 && !field.at(i).onBody &&
                                                     field.at(i).armed);
    Check("field: ... taken from the ground", ka::TakeNow(c, field.at(i), near, noHands, false) == ka::Take::Walked);
    // Full: the oldest goes.
    field.Clear();
    for (int k = 0; k < ka::Field::kMost + 2; ++k) {
        const float p[3] = {static_cast<float>(k) * 10.0f, 0.0f, 0.0f};
        field.AddGround(p);
    }
    Check("field: full keeps the newest", field.Count() == ka::Field::kMost);
    bool oldestGone = true;
    for (int k = 0; k < ka::Field::kMost; ++k) {
        if (field.at(k).used && field.at(k).at[0] < 15.0f) oldestGone = false;
    }
    Check("field: ... the oldest went", oldestGone);
}

}  // namespace

int main() {
    TestParse();
    TestDecide();
    TestPick();
    TestArc();
    TestOverTheTop();
    TestNoTurnBack();
    TestCount();
    TestField();
    std::printf("kunai_arc_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
