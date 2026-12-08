// Offline checks for the blade in Jin's right hand (src/game/HeldBlade.h): that the katana's
// numbers are what BladeTouch.h, SwordBody.h, ShowBlade and NativeDrop.h always used, and
// that the tanto, held in its reverse grip, has the same stops, pushes and speeds turned the
// other way: its tip below the fist, pushed out of walls, the ground and Jin's body away from
// them, its shorter blade, and the block segment of its own blade.
//
//   build\bin\held_blade_selftest.exe

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "game/BladeBlock.h"
#include "game/HeldBlade.h"
#include "game/SwingGate.h"

using namespace tsv;
namespace hb = tsv::heldblade;
namespace bt = tsv::bladetouch;
namespace sb = tsv::swordbody;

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

constexpr float kDt = 1.0f / 90.0f;
constexpr float kHandle = -4.7f;   // bout 152: its box Z -9.4 to 36.1
constexpr float kLength = 36.1f;

hb::Spec Tanto() { return hb::Tanto(kHandle, kLength, tanto::kGripDefault, tanto::kWeightDefault); }

// A frame whose Z is `way` (a unit vector), with its point `z` along it at `at`.
void Frame(const float at[3], const float way[3], float z, float out[16]) {
    float other[3] = {0.0f, 0.0f, 1.0f};
    if (std::fabs(way[2]) > 0.9f) {
        other[0] = 1.0f;
        other[2] = 0.0f;
    }
    float x[3], y[3];
    bt::Cross(other, way, x);
    const float size = std::sqrt(bt::Dot(x, x));
    for (float& v : x) {
        v /= size;
    }
    bt::Cross(way, x, y);
    for (int k = 0; k < 3; ++k) {
        out[k] = x[k];
        out[4 + k] = y[k];
        out[8 + k] = way[k];
        out[12 + k] = at[k] - way[k] * z;
    }
    out[3] = out[7] = out[11] = 0.0f;
    out[15] = 1.0f;
}

// The drawn right hand's joint that holds the katana as `katana` has it (the game's grip).
bool HandFor(const float katana[16], float hand[16]) {
    nativearms::HandTarget grip{};
    return hilt::Grip(katana, 0.0f, &grip) && hilt::HandJoint(grip, hand);
}

// The hand joint that holds the katana with its fist at `fist`, the katana's blade along `way`.
bool Hand(const float fist[3], const float way[3], float hand[16]) {
    float katana[16];
    Frame(fist, way, hilt::Middle(0.0f), katana);
    return HandFor(katana, hand);
}

float Dist(const float a[3], const float b[3]) { return bt::Distance(a, b); }

// --- The katana is as it always was --------------------------------------------------------
void TestKatanaUnchanged() {
    for (const float slide : {0.0f, -5.0f, hilt::kLowest}) {
        const hb::Spec s = hb::Katana(slide);
        const bt::Shape a = hb::TouchShape(s), b = bt::Straight(hilt::Middle(slide));
        float most = 0.0f;
        for (int i = 0; i < bt::kPoints; ++i) {
            for (int k = 0; k < 3; ++k) {
                most = std::fmax(most, std::fabs(a.local[i][k] - b.local[i][k]));
            }
            most = std::fmax(most, std::fabs(a.radius[i] - b.radius[i]));
        }
        Check("katana: BladeTouch.h's points and radii unchanged", most < 1.0e-4f);
        const sb::Shape c = hb::BodyShape(s), d = sb::Straight(hilt::Middle(slide));
        most = 0.0f;
        for (int i = 0; i < sb::kSamples; ++i) {
            for (int k = 0; k < 3; ++k) {
                most = std::fmax(most, std::fabs(c.local[i][k] - d.local[i][k]));
            }
            most = std::fmax(most, std::fabs(c.radius[i] - d.radius[i]));
        }
        for (int k = 0; k < 3; ++k) {
            most = std::fmax(most, std::fabs(c.hand[k] - d.hand[k]));
        }
        Check("katana: SwordBody.h's places unchanged", most < 1.0e-4f);
        float hand[16];
        const float fist[3] = {30, -20, 110}, way[3] = {0.6f, 0.0f, 0.8f};
        Check("katana: a hand", Hand(fist, way, hand));
        float mine[16], old[16];
        Check("katana: its frame from the hand", hb::FromHand(s, hand, mine) &&
                                                     hilt::SwordFromHand(hand, slide, old));
        most = 0.0f;
        for (int i = 0; i < 16; ++i) {
            most = std::fmax(most, std::fabs(mine[i] - old[i]));
        }
        Check("katana: the same frame as hilt::SwordFromHand", most < 1.0e-6f);
    }
    const hb::Spec s = hb::Katana(0.0f);
    bool same = true;
    for (int i = 0; i < swing::kPoints; ++i) {
        same = same && std::fabs(hb::SwingZ(s, i) - (5.0f + 10.0f * i)) < 1.0e-4f;
    }
    Check("katana: real hits and blocks from 5 to 85 (ShowBlade)", same);
    const nativedrop::Body body = hb::DropBody(s, true);
    Check("katana: its balance and curve as nativedrop::kKatana (whose fall is unchanged)",
          body.balance == nativedrop::kKatana.balance && body.point && body.curved);
    Check("katana: the full weight", hb::Weight(s, 0.7f) == 0.7f && s.curved);
}

// --- The tanto's reverse grip --------------------------------------------------------------
void TestReverseGeometry() {
    const hb::Spec t = Tanto();
    const hb::Spec k = hb::Katana(0.0f);
    Check("tanto: its points in order (pommel, hand, guard, blade, tip)",
          t.pommel < t.hand && t.hand < t.guard && t.guard < t.tip);
    Check("tanto: the hand 2.5 cm from the handle's middle toward the guard (bout 156)",
          std::fabs(t.hand - (kHandle + 2.5f)) < 1.0e-4f);
    const bt::Shape shape = hb::TouchShape(t);
    bool sorted = true;
    for (int i = 0; i + 1 < bt::kPoints; ++i) {
        sorted = sorted && shape.local[i][2] < shape.local[i + 1][2];
    }
    Check("tanto: BladeTouch.h's points go up its Z", sorted);
    Check("tanto: the same fist as the katana's",
          shape.radius[bt::kHand] == bt::kRadius[bt::kHand]);
    Check("tanto: lighter than the katana", t.mass < k.mass && hb::Weight(t, 0.7f) < 0.7f);
    Check("tanto: straight", !t.curved);

    // The fist held up, the katana's blade straight up out of it.
    const float fist[3] = {30.0f, -20.0f, 110.0f}, up[3] = {0.0f, 0.0f, 1.0f};
    float hand[16], kat[16], tan[16];
    Check("reverse: a hand", Hand(fist, up, hand));
    Check("reverse: both frames", hb::FromHand(k, hand, kat) && hb::FromHand(t, hand, tan));
    float kHand[3], tHand[3], kTip[3], tTip[3], tGuard[3], tPommel[3];
    const float a[3] = {0, 0, k.hand}, b[3] = {0, 0, t.hand}, c[3] = {0, 0, k.tip},
                d[3] = {0, 0, t.tip}, e[3] = {0, 0, t.guard}, f[3] = {0, 0, t.pommel};
    bt::ToWorld(a, kat, kHand);
    bt::ToWorld(b, tan, tHand);
    bt::ToWorld(c, kat, kTip);
    bt::ToWorld(d, tan, tTip);
    bt::ToWorld(e, tan, tGuard);
    bt::ToWorld(f, tan, tPommel);
    Check("reverse: both in the same fist", Dist(kHand, tHand) < 1.0e-3f);
    Check("reverse: the katana's tip above the fist", kTip[2] > kHand[2] + 80.0f);
    Check("reverse: the tanto's tip BELOW the fist", tTip[2] < tHand[2] - 35.0f);
    Check("reverse: its tip the length of its blade from the fist",
          std::fabs(Dist(tTip, tHand) - (t.tip - t.hand)) < 1.0e-3f);
    Check("reverse: its guard just below the fist, its pommel above",
          tGuard[2] < tHand[2] && tHand[2] - tGuard[2] < 3.0f && tPommel[2] > tHand[2]);
    Check("reverse: the blades run opposite ways", bt::Dot(kat + 8, tan + 8) < -0.999f);
    Check("reverse: the edge stays on the same side", bt::Dot(kat + 4, tan + 4) > 0.999f);

    // A turn of the wrist: the tanto's tip goes the other way from the katana's, by its
    // shorter lever (the tip's speed round the hilt, BlockHit.cpp and RealHit.cpp).
    float turned[16], kat2[16], tan2[16];
    {
        float katana[16];
        const float tilt[3] = {std::sin(0.05f), 0.0f, std::cos(0.05f)};
        Frame(fist, tilt, hilt::Middle(0.0f), katana);
        Check("speed: a turned hand", HandFor(katana, turned));
    }
    Check("speed: both frames", hb::FromHand(k, turned, kat2) && hb::FromHand(t, turned, tan2));
    float kTip2[3], tTip2[3];
    bt::ToWorld(c, kat2, kTip2);
    bt::ToWorld(d, tan2, tTip2);
    const float kMove[3] = {kTip2[0] - kTip[0], kTip2[1] - kTip[1], kTip2[2] - kTip[2]};
    const float tMove[3] = {tTip2[0] - tTip[0], tTip2[1] - tTip[1], tTip2[2] - tTip[2]};
    const float kSpeed = std::sqrt(bt::Dot(kMove, kMove)) / kDt;
    const float tSpeed = std::sqrt(bt::Dot(tMove, tMove)) / kDt;
    Check("speed: the tips go opposite ways", bt::Dot(kMove, tMove) < 0.0f);
    Check("speed: the tanto's tip by its own lever",
          std::fabs(tSpeed / kSpeed - (t.tip - t.hand) / (k.tip - k.hand)) < 0.02f);
}

// --- The block segment and real hits: its own blade ----------------------------------------
void TestBlockSegment() {
    const hb::Spec t = Tanto();
    const hb::Spec k = hb::Katana(0.0f);
    const float fist[3] = {30.0f, -20.0f, 110.0f}, up[3] = {0.0f, 0.0f, 1.0f};
    float hand[16], kat[16], tan[16];
    Hand(fist, up, hand);
    hb::FromHand(k, hand, kat);
    hb::FromHand(t, hand, tan);
    float first[3], last[3], kFirst[3], kLast[3], tHand[3];
    const float a[3] = {0, 0, hb::SwingZ(t, 0)}, b[3] = {0, 0, hb::SwingZ(t, swing::kPoints - 1)};
    const float c[3] = {0, 0, hb::SwingZ(k, 0)}, d[3] = {0, 0, hb::SwingZ(k, swing::kPoints - 1)};
    const float e[3] = {0, 0, t.hand};
    bt::ToWorld(a, tan, first);
    bt::ToWorld(b, tan, last);
    bt::ToWorld(c, kat, kFirst);
    bt::ToWorld(d, kat, kLast);
    bt::ToWorld(e, tan, tHand);
    Check("block: the tanto's segment starts just past its guard, below the fist",
          first[2] < tHand[2] && tHand[2] - first[2] < 5.0f);
    Check("block: and ends at its tip, below", std::fabs(last[2] - (tHand[2] - (t.tip - t.hand))) < 1e-3f);
    Check("block: its own length, not the katana's",
          std::fabs(Dist(first, last) - (t.tip - t.guard - 1.0f)) < 1e-3f &&
              Dist(kFirst, kLast) > 79.0f);
    Check("block: the katana's segment goes up from the same fist",
          kFirst[2] > tHand[2] && kLast[2] > kFirst[2] + 79.0f);
    // An attack coming down at 80 cm over the fist meets the katana, not the tanto.
    const float strike[3] = {30.0f, -20.0f, 190.0f};
    Check("block: a strike over the fist is the katana's to meet, not the tanto's",
          blade::PointToBlade(strike, kFirst, kLast) < 1.0f &&
              blade::PointToBlade(strike, first, last) > 70.0f);
    const float low[3] = {30.0f, -20.0f, 85.0f};
    Check("block: a strike under the fist is the tanto's",
          blade::PointToBlade(low, first, last) < 1.0f &&
              blade::PointToBlade(low, kFirst, kLast) > 20.0f);
}

// --- Walls and the ground (BladeTouch.h) ---------------------------------------------------
struct Box {
    float low[3], high[3];
};

struct World {
    std::vector<Box> boxes;
    bool Cast(const float from[3], const float to[3], float at[3], float out[3]) const {
        float best = 2.0f;
        for (const Box& box : boxes) {
            float enter = -1.0e9f, leave = 1.0e9f;
            int axis = -1;
            bool miss = false;
            for (int k = 0; k < 3; ++k) {
                const float d = to[k] - from[k];
                if (std::fabs(d) < 1.0e-6f) {
                    miss = miss || from[k] <= box.low[k] || from[k] >= box.high[k];
                    continue;
                }
                const float a = (box.low[k] - from[k]) / d, b = (box.high[k] - from[k]) / d;
                if (std::min(a, b) > enter) {
                    enter = std::min(a, b);
                    axis = k;
                }
                leave = std::min(leave, std::max(a, b));
            }
            if (miss || axis < 0 || enter > leave || enter < 0.0f || enter > 1.0f ||
                enter >= best) {
                continue;
            }
            best = enter;
            for (int k = 0; k < 3; ++k) {
                at[k] = from[k] + (to[k] - from[k]) * enter;
                out[k] = 0.0f;
            }
            out[axis] = to[axis] > from[axis] ? -1.0f : 1.0f;
        }
        return best <= 1.0f;
    }
    float Depth(const float p[3], float radius) const {
        float most = -1.0e9f;
        for (const Box& box : boxes) {
            float in = 1.0e9f;
            for (int k = 0; k < 3; ++k) {
                in = std::min(in, std::min(p[k] - box.low[k], box.high[k] - p[k]));
            }
            most = std::max(most, in + radius);
        }
        return most;
    }
};

struct Run {
    float deepest = -1.0e9f;
    bool touched = false;
    float player[bt::kPoints][3] = {};
    float drawn[bt::kPoints][3] = {};
};

// The fist from `from` to `to` in `steps`, the katana's blade of that hand along `way`, the
// blade of `spec` stopped by `world`.
Run Move(const World& world, const hb::Spec& spec, const float from[3], const float to[3],
         const float way[3], int steps) {
    Run run;
    bt::Blade blade;
    const bt::Shape shape = hb::TouchShape(spec);
    const float anchor[3] = {0.0f, 0.0f, 150.0f};
    for (int i = 0; i <= steps; ++i) {
        const float t = static_cast<float>(i) / steps;
        const float fist[3] = {from[0] + (to[0] - from[0]) * t, from[1] + (to[1] - from[1]) * t,
                               from[2] + (to[2] - from[2]) * t};
        float hand[16], sword[16];
        if (!Hand(fist, way, hand) || !hb::FromHand(spec, hand, sword)) {
            Check("walls: a frame", false);
            return run;
        }
        blade.Update(anchor, sword, shape, true, kDt, bt::kTurnLength,
                     [&world](const float* a, const float* b, float* at, float* out) {
                         return world.Cast(a, b, at, out);
                     });
        const bt::Correction fix = bt::Apply(blade.contact(), sword, shape, bt::kTurnLength);
        float pivot[3];
        bt::ToWorld(shape.local[bt::kHand], sword, pivot);
        for (int p = 0; p < bt::kPoints; ++p) {
            bt::ToWorld(shape.local[p], sword, run.player[p]);
            bt::Place(fix, pivot, run.player[p], run.drawn[p]);
            run.deepest = std::max(run.deepest, world.Depth(run.drawn[p], shape.radius[p] - 0.3f));
        }
        run.touched = run.touched || blade.touching();
    }
    return run;
}

void TestWalls() {
    const hb::Spec t = Tanto();
    const hb::Spec k = hb::Katana(0.0f);
    World floor;
    floor.boxes = {{{-500.0f, -500.0f, -200.0f}, {500.0f, 500.0f, 0.0f}}};
    const float up[3] = {0.0f, 0.0f, 1.0f};
    // The fist lowered to 25 cm over the ground: the tanto's tip (38 cm under it) would be
    // 13 cm in. It stops on the ground, and is pushed up, away from it.
    {
        const float from[3] = {40.0f, 0.0f, 80.0f}, to[3] = {40.0f, 0.0f, 25.0f};
        const Run run = Move(floor, t, from, to, up, 40);
        Check("ground: the tanto touched it", run.touched);
        Check("ground: never in it", run.deepest <= 0.0f);
        Check("ground: its tip pushed up out of it",
              run.drawn[bt::kTip][2] > run.player[bt::kTip][2] + 5.0f &&
                  run.drawn[bt::kTip][2] >= t.tipRadius - 0.3f);
        // The katana in the same fist points up: the ground is nowhere near it.
        const Run katana = Move(floor, k, from, to, up, 40);
        Check("ground: the katana in the same fist does not touch it (it points up)",
              !katana.touched);
    }
    // 50 cm over the ground with the blade down: the tanto (38 cm under the fist) does not
    // reach it; the katana turned down (84 cm) does.
    {
        const float from[3] = {40.0f, 0.0f, 90.0f}, to[3] = {40.0f, 0.0f, 50.0f};
        const Run run = Move(floor, t, from, to, up, 30);
        Check("short: the tanto 50 cm up does not reach the ground", !run.touched);
        const float down[3] = {0.0f, 0.0f, -1.0f};
        const Run katana = Move(floor, k, from, to, down, 30);
        Check("short: the katana turned down does", katana.touched && katana.deepest <= 0.0f);
    }
    // A wall in front (x over 60): the fist held level, the katana's blade pointing back at
    // the player (-X), so the tanto's points at the wall (+X). Pushed toward it, it stops,
    // pushed back out (-X), away from the wall.
    {
        World wall;
        wall.boxes = {{{60.0f, -500.0f, -500.0f}, {500.0f, 500.0f, 500.0f}}};
        const float back[3] = {-1.0f, 0.0f, 0.0f};
        const float from[3] = {0.0f, 0.0f, 110.0f}, to[3] = {45.0f, 0.0f, 110.0f};
        const Run run = Move(wall, t, from, to, back, 45);
        Check("wall: the tanto's tip met it", run.touched);
        Check("wall: never in it", run.deepest <= 0.0f);
        Check("wall: pushed out away from it (-X)",
              run.drawn[bt::kTip][0] < run.player[bt::kTip][0] - 5.0f &&
                  run.drawn[bt::kTip][0] <= 60.0f);
    }
}

// --- Jin's body (SwordBody.h) --------------------------------------------------------------
sb::Joints Standing() {
    sb::Joints j;
    j.torso = true;
    const float hips[3] = {0, 0, 100}, chest[3] = {0, 0, 140};
    std::memcpy(j.hips, hips, sizeof(hips));
    std::memcpy(j.chest, chest, sizeof(chest));
    return j;
}

void TestBody() {
    const hb::Spec t = Tanto();
    const hb::Spec k = hb::Katana(0.0f);
    sb::Capsule caps[sb::kMostCapsules];
    sb::Build(Standing(), caps);
    // The fist in front of his belly, the katana's blade of that hand pointing away from him
    // (+X): the tanto's points at him. Brought in toward him, it stops at his belly.
    const float away[3] = {1.0f, 0.0f, 0.0f};
    for (const hb::Spec* spec : {&t, &k}) {
        const sb::Shape shape = hb::BodyShape(*spec);
        sb::Stopper stopper;
        float worst = 0.0f, pushed = 0.0f;
        bool touched = false;
        for (int step = 0; step <= 40; ++step) {
            const float fist[3] = {70.0f - step, -5.0f, 115.0f};
            float hand[16], sword[16];
            Hand(fist, away, hand);
            hb::FromHand(*spec, hand, sword);
            const bt::Correction fix = stopper.Update(sword, shape, caps, sb::kMostCapsules,
                                                      nullptr, 0, true, kDt, bt::kTurnLength);
            float pivot[3];
            bt::ToWorld(shape.hand, sword, pivot);
            for (int i = 0; i < sb::kSamples; ++i) {
                float p[3], d[3];
                bt::ToWorld(shape.local[i], sword, p);
                bt::Place(fix, pivot, p, d);
                for (int c = 0; c < sb::kMostCapsules; ++c) {
                    if (sb::Present(caps[c])) {
                        worst = std::fmax(worst, caps[c].radius + shape.radius[i] -
                                                     sb::FromAxis(d, caps[c]));
                    }
                }
                if (i == sb::kSamples - 1) {
                    pushed = d[0] - p[0];  // +X: away from him
                }
            }
            touched = touched || stopper.touching();
        }
        if (spec == &t) {
            Check("body: the tanto's tip stops at his belly", touched);
            Check("body: never in him", worst < 0.2f);
            Check("body: pushed out away from him (+X)", pushed > 5.0f);
        } else {
            Check("body: the katana in the same fist points away from him: no touch", !touched);
        }
    }
}

// --- Its fall (NativeDrop.h) ---------------------------------------------------------------
void TestDrop() {
    const hb::Spec t = Tanto();
    const nativedrop::Body body = hb::DropBody(t, true);
    Check("drop: all of it, from its pommel to its tip",
          body.all.from == t.pommel && body.all.to == t.tip && body.point && !body.curved);
    const nativedrop::Part handle = hb::Handle(t);
    Check("drop: its handle to take it again", handle.from == t.pommel && handle.to == t.guard);
    // Dropped point down from 60 cm, fast: no rays, it lands at foot height, stuck point in.
    nativedrop::Fallen fallen;
    float place[16];
    const float at[3] = {0.0f, 0.0f, 60.0f}, down[3] = {0.0f, 0.0f, -1.0f};
    Frame(at, down, 0.0f, place);
    const float v[3] = {0.0f, 0.0f, -400.0f};
    Check("drop: it falls", fallen.Drop(place, v, 0.0f, body));
    for (int i = 0; i < 200 && !fallen.resting(); ++i) {
        fallen.Update(kDt);
    }
    Check("drop: it comes to rest", fallen.resting());
    const float* p = fallen.place();
    float tip[3];
    const float local[3] = {0, 0, t.tip};
    bt::ToWorld(local, p, tip);
    Check("drop: never far under the ground", tip[2] > -nativedrop::kStickMost - 1.0f);
}

// Why the blade does not reach real hits (SwingGate.h, bout 163): the reasons, in order.
void TestSwingGate() {
    namespace sg = tsv::swinggate;
    Check("gate: a held, rigid blade is given", sg::WhyDropped(true, true, true) == sg::Drop::None);
    Check("gate: no katana", sg::WhyDropped(false, false, false) == sg::Drop::NotHeld);
    Check("gate: no root", sg::WhyDropped(true, false, false) == sg::Drop::NoRoot);
    Check("gate: not rigid", sg::WhyDropped(true, true, false) == sg::Drop::NotRigid);
    const float rigid[16] = {0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1, 0, 5, 6, 7, 1};
    float scaled[16];
    for (int i = 0; i < 16; ++i) {
        scaled[i] = rigid[i] * (i < 12 ? 1.05f : 1.0f);
    }
    Check("gate: a turned matrix is off by nothing", sg::RigidError(rigid) < 1.0e-6f);
    Check("gate: 5% scale is off by about 0.1",
          std::fabs(sg::RigidError(scaled) - 0.1025f) < 1.0e-3f);
    float bad[16];
    for (int i = 0; i < 16; ++i) {
        bad[i] = rigid[i];
    }
    bad[0] = NAN;
    Check("gate: NAN is off by NAN", std::isnan(sg::RigidError(bad)));
    // Bout 163: the blade known, Jin read, real hits on, but no ray from the game on the
    // camera's thread yet: the swing path is shut for that, and says so.
    Check("gate: open", sg::WhyShut(false, true, true, false, true, true, true) ==
                            sg::Shut::Open);
    Check("gate: bout 163, no rays yet", sg::WhyShut(false, true, true, false, true, true,
                                                     false) == sg::Shut::NoRays);
    Check("gate: no blade before no rays", sg::WhyShut(false, true, true, false, true, false,
                                                       false) == sg::Shut::NoBlade);
    Check("gate: off first", sg::WhyShut(false, false, false, true, false, false, false) ==
                                 sg::Shut::Off);
    Check("gate: dead before all", sg::WhyShut(true, false, false, true, false, false, false) ==
                                       sg::Shut::Dead);
    Check("gate: names", std::string(sg::Name(sg::Shut::NoRays)).find("ray") != std::string::npos);
    // The blade's tick from another thread, a clock tick ahead of the reader's: fresh, not
    // 2^64 ms old.
    Check("fresh: just set", sg::Fresh(1000, 1050, 100));
    Check("fresh: set after the reader's clock", sg::Fresh(1016, 1000, 100));
    Check("fresh: too old", !sg::Fresh(1000, 1101, 100));
    Check("fresh: never set", !sg::Fresh(0, 1000, 100));
}

}  // namespace

// The pinch (bout 230): the tanto beside the katana in one fist, under the fingers.
void TestPinch() {
    for (int side = 0; side < 2; ++side) {
        float by[3];
        const bool ok = hb::PinchOffset(side, by);
        Check("pinch: an offset for either hand", ok && std::fabs(std::hypot(by[0], by[1]) - hb::kPinchApart) < 1e-4f &&
                                                      by[2] == hb::kPinchUp);
        // Across the handle from the palm: away from where the wrist lies round it.
        tsv::nativearms::HandTarget hand{};
        constexpr float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        tsv::dualwield::HandOnFrame(side, kIdentity, 0.0f, &hand);
        Check("pinch: on the fingers' side", by[0] * hand.wrist[0] + by[1] * hand.wrist[1] < 0.0f);
        // The tanto's frame from a hand: pinched, it is moved by the offset in the grip frame,
        // and turned the same.
        hb::Spec plain = hb::InHand(hb::Tanto(-4.7f, 36.0f, 2.5f, 0.35f), side, tsv::dualwield::Grip::Forward);
        hb::Spec pinched = plain;
        pinched.pinch = true;
        float joint[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 5, -3, 100, 1}, a[16], b[16], grip[16];
        const bool both = hb::FromHand(plain, joint, a) && hb::FromHand(pinched, joint, b) &&
                          tsv::dualwield::GripFrame(side, joint, 0.0f, grip);
        float moved[3] = {b[12] - a[12], b[13] - a[13], b[14] - a[14]}, inGrip[3];
        for (int k = 0; k < 3; ++k) {
            inGrip[k] = moved[0] * grip[k * 4] + moved[1] * grip[k * 4 + 1] + moved[2] * grip[k * 4 + 2];
        }
        float turned = 0.0f;
        for (int i = 0; i < 11; ++i) {
            turned = std::fmax(turned, std::fabs(a[i] - b[i]));
        }
        Check("pinch: the frame moved by the offset, not turned",
              both && turned < 1e-5f && std::fabs(inGrip[0] - by[0]) < 1e-3f &&
                  std::fabs(inGrip[1] - by[1]) < 1e-3f && std::fabs(inGrip[2] - by[2]) < 1e-3f);
        tsv::nativearms::HandTarget back{};
        Check("pinch: HandFor is its inverse", hb::HandFor(pinched, b, &back));
    }
}

int main() {
    TestKatanaUnchanged();
    TestReverseGeometry();
    TestBlockSegment();
    TestWalls();
    TestBody();
    TestDrop();
    TestSwingGate();
    TestPinch();
    std::printf("held_blade_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
