// Offline checks for the arrows' in-flight aim (src/game/ArrowAim.h) and the arc and steer it
// shares with the kunai (src/game/KunaiArc.h): vr_bow.txt's words, the target pick (the cone, the
// one looked at, a volley's untaken, point blank, out of reach), his aim point, the shared arc
// flown at an arrow's own speed and gravity into a still and a running enemy (never faster than
// its most, never back), the let-go rules and the hit judged from the game's hit place.
//   build\bin\arrow_aim_selftest.exe

#include <cmath>
#include <cstdio>

#include "game/ArrowAim.h"

namespace aa = tsv::arrowaim;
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

constexpr float kArrowSpeed = 12800.0f;  // the game's at a full draw (logs of 2026-12-16)
constexpr float kWeakSpeed = 12000.0f;   // at a draw of 0.53
constexpr float kGravity = 980.0f;       // an arrow's +0x370 (0, 0, -980)

// A point `m` metres away, `deg` degrees left of +X, `up` cm high.
void At(float m, float deg, float up, float out[3]) {
    out[0] = m * 100.0f * std::cos(deg * aa::kDegree);
    out[1] = m * 100.0f * std::sin(deg * aa::kDegree);
    out[2] = up;
}

void TestParse() {
    const aa::Config d = aa::Parse("");
    Check("parse: defaults", d.on && d.coneDeg == 8.0f && d.fanConeDeg == 12.0f && d.target == aa::Target::Head &&
                                 d.rangeCm == 4000.0f);
    Check("parse: null text", aa::Parse(nullptr) == d);
    const aa::Config w = aa::Parse("1 20 12 0 1 1 3 2\narrow_aim on\narrow_aim_cone 6\narrow_aim_fan_cone 15\n"
                                   "arrow_aim_target chest\narrow_aim_range 30\n");
    Check("parse: words after vr_bow's numbers", w.on && w.coneDeg == 6.0f && w.fanConeDeg == 15.0f &&
                                                     w.target == aa::Target::Chest && w.rangeCm == 3000.0f);
    Check("parse: arrow_aim off", !aa::Parse("arrow_aim off").on);
    Check("parse: arrow_aim OFF", !aa::Parse("arrow_aim OFF\n").on);
    Check("parse: arrow_aim=off", !aa::Parse("arrow_aim=off").on);
    Check("parse: another word is not arrow_aim", aa::Parse("arrow_aim_cone 9 off").on);
    Check("parse: arrow_aim offish is not off", aa::Parse("arrow_aim offish").on);
    Check("parse: Chest", aa::Parse("arrow_aim_target Chest").target == aa::Target::Chest);
    Check("parse: head", aa::Parse("arrow_aim_target head").target == aa::Target::Head);
    Check("parse: a target not known keeps the head", aa::Parse("arrow_aim_target legs").target == aa::Target::Head);
    const aa::Config bad = aa::Parse("arrow_aim_cone 0.5 arrow_aim_fan_cone 45 arrow_aim_range 200");
    Check("parse: out of range keeps the default", bad.coneDeg == 8.0f && bad.fanConeDeg == 12.0f &&
                                                       bad.rangeCm == 4000.0f);
    Check("cone: a single shot's", aa::ConeFor(d, 1) == 8.0f);
    Check("cone: a fan's", aa::ConeFor(d, 3) == 12.0f);
    // The kunai's words read the same through the shared WordAt.
    float v = 0.0f;
    Check("words: kunai's still read", ka::WordValue("kunai_cone: 45", "kunai_cone", &v) && v == 45.0f);
    Check("words: not a number", !ka::WordValue("kunai_cone x", "kunai_cone", &v));
    Check("words: a longer word is not it", !ka::WordValue("kunai_cone_x 3", "kunai_cone", &v));
}

void TestReach() {
    const float from[3] = {0.0f, 0.0f, 150.0f};
    float far[3];
    At(40.0f, 0.0f, 160.0f, far);
    Check("reach: a full draw reaches 40 m", aa::Reachable(kArrowSpeed, kGravity, from, far));
    Check("reach: a weak one too", aa::Reachable(kWeakSpeed, kGravity, from, far));
    Check("reach: 15 m/s does not", !aa::Reachable(1500.0f, kGravity, from, far));
    Check("reach: no gravity always", aa::Reachable(1500.0f, 0.0f, from, far));
    Check("reach: no speed never", !aa::Reachable(0.0f, kGravity, from, far));
    float high[3];
    At(5.0f, 0.0f, 3000.0f, high);
    Check("reach: 28 m straight up is past 20 m/s", !aa::Reachable(2000.0f, kGravity, from, high));
}

void TestPick() {
    const float from[3] = {0.0f, 0.0f, 150.0f};
    const float dir[3] = {1.0f, 0.0f, 0.0f};
    float points[6][3];
    At(20.0f, 3.0f, 160.0f, points[0]);   // in the cone, far
    At(12.0f, -5.0f, 160.0f, points[1]);  // in the cone, nearer
    At(8.0f, 30.0f, 160.0f, points[2]);   // nearest, out of the cone
    At(60.0f, 0.0f, 160.0f, points[3]);   // out of range
    At(1.0f, 0.0f, 150.0f, points[4]);    // point blank
    At(25.0f, 1.0f, 160.0f, points[5]);   // on the line, farthest in the cone
    const aa::Choice c = aa::PickTarget(from, dir, points, 6, 4000.0f, 8.0f, nullptr, nullptr, kArrowSpeed, kGravity);
    Check("pick: the nearest in the cone", c.pick.index == 1 && !c.looked && !c.shared);
    Check("pick: counts", c.pick.inRange == 5 && c.pick.inCone == 4 && c.tooNear == 1);
    Check("pick: its angle", c.pick.offDeg > 4.0f && c.pick.offDeg < 6.0f);
    Check("pick: its distance", Near(c.pick.cm, 1200.0f, 5.0f));
    // The player looks at the far one on the line: he is taken.
    aa::Look look;
    look.eye[0] = 0.0f;
    look.eye[1] = 0.0f;
    look.eye[2] = 165.0f;
    float gaze[3] = {points[5][0] - look.eye[0], points[5][1] - look.eye[1], points[5][2] - look.eye[2]};
    ka::Unit(gaze, look.dir);
    const aa::Choice l = aa::PickTarget(from, dir, points, 6, 4000.0f, 8.0f, &look, nullptr, kArrowSpeed, kGravity);
    Check("pick: the one looked at first", l.pick.index == 5 && l.looked && l.lookDeg < 1.0f);
    // Looking away (at the one out of the cone): the nearest in the cone, not him.
    float away[3] = {points[2][0], points[2][1], points[2][2] - 165.0f};
    ka::Unit(away, look.dir);
    const aa::Choice a = aa::PickTarget(from, dir, points, 6, 4000.0f, 8.0f, &look, nullptr, kArrowSpeed, kGravity);
    Check("pick: one looked at outside the cone is not taken", a.pick.index == 1 && !a.looked);
    // A volley: the nearest taken, the next one gets the other.
    bool taken[6] = {false, true, false, false, false, false};
    const aa::Choice v = aa::PickTarget(from, dir, points, 6, 4000.0f, 8.0f, nullptr, taken, kArrowSpeed, kGravity);
    Check("pick: a volley takes the untaken", v.pick.index == 0 && !v.shared);
    bool all[6] = {true, true, true, true, true, true};
    const aa::Choice s = aa::PickTarget(from, dir, points, 6, 4000.0f, 8.0f, nullptr, all, kArrowSpeed, kGravity);
    Check("pick: all taken: the nearest shared", s.pick.index == 1 && s.shared);
    // A wider fan cone takes the one 30 deg off only when it is that wide.
    const aa::Choice w = aa::PickTarget(from, dir, points + 2, 1, 4000.0f, 12.0f, nullptr, nullptr, kArrowSpeed, kGravity);
    Check("pick: 30 deg off is out of a 12 deg cone", w.pick.index < 0 && w.pick.inRange == 1 && w.pick.inCone == 0);
    // Past the reach of a slow arrow: not taken.
    const aa::Choice slow = aa::PickTarget(from, dir, points, 2, 4000.0f, 8.0f, nullptr, nullptr, 1000.0f, kGravity);
    Check("pick: beyond the reach of its speed", slow.pick.index < 0 && slow.beyondReach == 2);
    Check("pick: none", aa::PickTarget(from, dir, points, 0, 4000.0f, 8.0f, nullptr, nullptr, kArrowSpeed, kGravity)
                            .pick.index < 0);
    const float zero[3] = {0.0f, 0.0f, 0.0f};
    Check("pick: no line", aa::PickTarget(from, zero, points, 6, 4000.0f, 8.0f, nullptr, nullptr, kArrowSpeed,
                                          kGravity)
                               .pick.index < 0);
}

void TestAimPoint() {
    const float feet[3] = {1000.0f, 0.0f, 0.0f};
    const float head[3] = {1000.0f, 5.0f, 158.0f};
    const float neck[3] = {1000.0f, 4.0f, 145.0f};
    const float chest[3] = {1000.0f, 2.0f, 115.0f};
    float out[3];
    Check("aim: his head joint", aa::AimPoint(aa::Target::Head, head, neck, chest, feet, out) && out[2] == 158.0f);
    Check("aim: his chest's middle", aa::AimPoint(aa::Target::Chest, head, neck, chest, feet, out) &&
                                         Near(out[2], 130.0f, 0.01f) && Near(out[1], 3.0f, 0.01f));
    Check("aim: the chest alone", aa::AimPoint(aa::Target::Chest, nullptr, nullptr, chest, feet, out) &&
                                      out[2] == 115.0f);
    Check("aim: no bones: the head's height", !aa::AimPoint(aa::Target::Head, nullptr, nullptr, nullptr, feet, out) &&
                                                  out[2] == aa::kHeadCm && out[0] == 1000.0f);
    Check("aim: no bones: the chest's height",
          !aa::AimPoint(aa::Target::Chest, nullptr, nullptr, nullptr, feet, out) && out[2] == aa::kChestCm);
    const float wild[3] = {5000.0f, 0.0f, 0.0f};
    Check("aim: a bone far from him is not believed",
          !aa::AimPoint(aa::Target::Head, wild, neck, chest, feet, out) && out[2] == aa::kHeadCm);
}

struct Flown {
    float closest = 1.0e9f;
    float first[3] = {};
    float fastest = 0.0f;     // times the arc's speed
    float leastAhead = 1.0f;  // the least cosine between a step and the arrow's first line
    float lastPitch = 10.0f;
    bool onlyDown = true;     // its point only turned down
};

// Flies the arc at `hz` with `gravity`, as the game does between two steers; the target moves by
// `move` cm/s. Sweeps each step, as the game's hit does.
Flown Fly(const ka::Arc& arc, float aim[3], const float move[3], float gravity, float hz) {
    Flown f;
    float at[3] = {arc.p0[0], arc.p0[1], arc.p0[2]};
    const float dt = 1.0f / hz;
    for (int i = 0; i < 600; ++i) {
        const float t = static_cast<float>(i) * dt;
        float v[3];
        ka::Steer(arc, aim, t, dt, at, v);
        if (i == 0) ka::Unit(v, f.first);
        const float s = ka::Len(v) / arc.speed;
        if (s > f.fastest) f.fastest = s;
        float u[3];
        if (ka::Unit(v, u)) {
            const float c = ka::Dot(u, arc.dir);
            if (c < f.leastAhead) f.leastAhead = c;
            const float pitch = std::atan2(u[2], std::sqrt(u[0] * u[0] + u[1] * u[1]));
            if (pitch > f.lastPitch + 0.02f) f.onlyDown = false;
            f.lastPitch = pitch;
        }
        v[2] -= gravity * dt;
        const float was[3] = {at[0], at[1], at[2]};
        for (int k = 0; k < 3; ++k) {
            at[k] += v[k] * dt;
            aim[k] += move[k] * dt;
        }
        const float d = aa::SweptDistance(was, at, aim);
        if (d < f.closest) f.closest = d;
        if (d < 10.0f) break;
    }
    return f;
}

void TestArc() {
    const float still[3] = {0.0f, 0.0f, 0.0f};
    const float from[3] = {0.0f, 0.0f, 150.0f};
    // Loosed level along +X; his head 20 m away, 6 deg to the left and 160 cm up.
    const float dir[3] = {1.0f, 0.0f, 0.0f};
    float head[3];
    At(20.0f, 6.0f, 160.0f, head);
    ka::Arc arc;
    Check("arc: made", aa::MakeArc(from, dir, head, kArrowSpeed, kGravity, &arc) && arc.aimed);
    Check("arc: the arrow's own gravity and most", arc.gravity == kGravity && arc.mostSpeed == aa::kMostSpeed &&
                                                       arc.speed == kArrowSpeed);
    Check("arc: its time is the arrow's", arc.seconds > 0.14f && arc.seconds < 0.18f);
    float live[3] = {head[0], head[1], head[2]};
    const Flown f = Fly(arc, live, still, kGravity, 90.0f);
    Check("arc: ends in his head", f.closest < 10.0f);
    Check("arc: leaves along its line", f.first[0] > 0.99f);
    Check("arc: never faster than its most", f.fastest <= aa::kMostSpeed + 1e-3f);
    Check("arc: never back", f.leastAhead > 0.9f);
    // At a game's 60 Hz, too.
    float live60[3] = {head[0], head[1], head[2]};
    Check("arc: ends in him at 60 Hz", Fly(arc, live60, still, kGravity, 60.0f).closest < 10.0f);
    // He runs across at 5 m/s: the arc follows him.
    float runner[3];
    At(25.0f, -4.0f, 160.0f, runner);
    ka::Arc run;
    aa::MakeArc(from, dir, runner, kArrowSpeed, kGravity, &run);
    const float across[3] = {0.0f, 500.0f, 0.0f};
    Check("arc: follows a running enemy", Fly(run, runner, across, kGravity, 90.0f).closest < 10.0f);
    // A far shot bows over the line by the arrow's own drop, its point only turning down.
    float farHead[3];
    At(40.0f, 0.0f, 160.0f, farHead);
    ka::Arc lob;
    aa::MakeArc(from, dir, farHead, kArrowSpeed, kGravity, &lob);
    float end[3];
    ka::EndOf(lob, farHead, end);
    const float t = ka::Dist(end, from) / kArrowSpeed;
    Check("arc: over the line by its drop", ka::Bow(lob, end) >= 0.5f * ka::Lift(t, kGravity) - 0.5f);
    float liveFar[3] = {farHead[0], farHead[1], farHead[2]};
    const Flown far = Fly(lob, liveFar, still, kGravity, 90.0f);
    Check("arc: a far one ends in him", far.closest < 10.0f);
    Check("arc: ... its point only turning down", far.onlyDown);
    // A weaker draw (slower) lobs higher, as its own flight would.
    ka::Arc weak;
    aa::MakeArc(from, dir, farHead, kWeakSpeed * 0.5f, kGravity, &weak);
    Check("arc: a slower arrow lobs higher", weak.p1[2] > lob.p1[2] + 1.0f);
    // No gravity: no lift over the line to him.
    ka::Arc flat;
    aa::MakeArc(from, dir, farHead, kArrowSpeed, 0.0f, &flat);
    Check("arc: no gravity, no lift", Near(flat.p1[2], 0.5f * (from[2] + farHead[2]), 0.5f));
    // The kunai's arc keeps its own: its gravity and most speed.
    ka::Arc kunai;
    ka::MakeArc(from, dir, head, 5500.0f, 1.0f, &kunai);
    Check("arc: the kunai's defaults", kunai.gravity == ka::kGravityCm && kunai.mostSpeed == ka::kMostSpeed);
    // The steer's most: a kunai's 1.6, an arrow's 1.25 (asked far behind its place on the curve).
    float behind[3] = {from[0] - 500.0f, from[1], from[2]};
    float v[3];
    ka::Steer(arc, head, 0.1f, 1.0f / 90.0f, behind, v);
    Check("steer: an arrow at most 1.25 times", ka::Len(v) <= aa::kMostSpeed * kArrowSpeed + 1.0f &&
                                                     ka::Len(v) > kArrowSpeed);
    ka::Steer(kunai, head, 0.1f, 1.0f / 90.0f, behind, v);
    Check("steer: a kunai at most 1.6 times", ka::Len(v) <= ka::kMostSpeed * 5500.0f + 1.0f &&
                                                  ka::Len(v) > aa::kMostSpeed * 5500.0f);
    Check("arc: no speed is no arc", !aa::MakeArc(from, dir, head, 0.0f, kGravity, &arc));
}

void TestGiveUp() {
    aa::State s;
    s.offDeg = 3.0f;
    s.d = 800.0f;
    Check("quit: steered on", aa::GiveUp(s, 8.0f) == aa::Quit::None);
    aa::State gone = s;
    gone.known = false;
    Check("quit: gone", aa::GiveUp(gone, 8.0f) == aa::Quit::Gone);
    aa::State down = s;
    down.down = true;
    Check("quit: down", aa::GiveUp(down, 8.0f) == aa::Quit::Down);
    aa::State left = s;
    left.offDeg = 8.0f + aa::kLeaveDeg + 0.5f;
    Check("quit: left the cone", aa::GiveUp(left, 8.0f) == aa::Quit::Left);
    left.offDeg = 8.0f + aa::kLeaveDeg - 0.5f;
    Check("quit: a little past the cone is still steered", aa::GiveUp(left, 8.0f) == aa::Quit::None);
    Check("quit: a fan's wider cone", aa::GiveUp(left, 12.0f) == aa::Quit::None);
    aa::State passed = s;
    passed.closest = 30.0f;
    passed.d = 250.0f;
    Check("quit: passed him", aa::GiveUp(passed, 8.0f) == aa::Quit::Passed);
    Check("quit: names", aa::QuitName(aa::Quit::Down)[0] != '?' && aa::QuitName(aa::Quit::Left)[0] != '?');
}

void TestEnd() {
    const float a[3] = {0.0f, 0.0f, 0.0f};
    const float b[3] = {200.0f, 0.0f, 0.0f};
    const float p[3] = {100.0f, 30.0f, 0.0f};
    Check("swept: the middle of the step", Near(aa::SweptDistance(a, b, p), 30.0f, 0.01f));
    const float behind[3] = {-50.0f, 0.0f, 0.0f};
    Check("swept: behind the step", Near(aa::SweptDistance(a, b, behind), 50.0f, 0.01f));
    Check("swept: no step", Near(aa::SweptDistance(a, a, p), ka::Len(p), 0.01f));
    const float feet[3] = {500.0f, 0.0f, 10.0f};
    float over = 0.0f;
    const float inHead[3] = {505.0f, 8.0f, 170.0f};
    Check("on him: his head", aa::OnHim(inHead, feet, &over) && Near(over, 160.0f, 0.01f));
    const float wall[3] = {500.0f, 200.0f, 150.0f};
    Check("on him: a wall beside him is not", !aa::OnHim(wall, feet, &over));
    const float sky[3] = {500.0f, 0.0f, 400.0f};
    Check("on him: over his head is not", !aa::OnHim(sky, feet, &over));
    aa::Tally t;
    Check("tally: none", !t.Any());
    ++t.hit;
    Check("tally: one", t.Any());
}

}  // namespace

int main() {
    TestParse();
    TestReach();
    TestPick();
    TestAimPoint();
    TestArc();
    TestGiveUp();
    TestEnd();
    std::printf("arrow_aim_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
