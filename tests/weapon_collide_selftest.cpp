// Offline checks for the weapon system's collision layer (src/game/WeaponCollide.h): two
// capsules that cross, two held weapons kept apart each on its own side (also a fast swing
// through in one image), letting them pass when pushed too far, the clash and the touch, the
// body stop for every WeaponDef, and two-handing left alone.
//
//   build\bin\weapon_collide_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/CollisionLayer.h"
#include "game/ShieldStop.h"
#include "game/WeaponCollide.h"

using namespace tsv;
namespace wc = tsv::weaponcollide;
namespace w = tsv::weapon;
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

// A weapon's frame: its hand point (`handZ` along it) at `hand`, its +Z along `way`, its X at
// right angles to that.
void MakeFrame(const float hand[3], const float way[3], float handZ, float out[16]) {
    float other[3] = {0.0f, 0.0f, 1.0f};
    if (std::fabs(way[2]) > 0.9f) {
        other[0] = 1.0f;
        other[2] = 0.0f;
    }
    float x[3], y[3];
    bt::Cross(other, way, x);
    const float size = std::sqrt(bt::Dot(x, x));
    for (int k = 0; k < 3; ++k) {
        x[k] /= size;
    }
    bt::Cross(way, x, y);
    for (int k = 0; k < 3; ++k) {
        out[k] = x[k];
        out[4 + k] = y[k];
        out[8 + k] = way[k];
        out[12 + k] = hand[k] - way[k] * handZ;
    }
    out[3] = out[7] = out[11] = 0.0f;
    out[15] = 1.0f;
}

w::WeaponDef Tanto() { return w::TantoDef(-4.7f, 36.1f, tanto::kGripDefault, tanto::kWeightDefault); }

w::WeaponDef Spear() {
    w::WeaponDef spear;
    spear.name = "a spear";
    spear.spec = hb::Katana(0.0f);
    spear.spec.curved = false;
    spear.spec.pommel = -60.0f;
    spear.spec.tip = 180.0f;
    spear.spec.mass = 1.8f;
    spear.handle = w::HandleSpan{-60.0f, 60.0f};
    return spear;
}

float Moved(const wc::Shape& s, const float frame[16], const bt::Correction& fix) {
    float player[wc::kPoints][3], drawn[wc::kPoints][3];
    wc::Points(s, frame, bt::Correction(), player);
    wc::Points(s, frame, fix, drawn);
    float most = 0.0f;
    for (int i = 0; i < wc::kPoints; ++i) {
        most = std::fmax(most, bt::Distance(player[i], drawn[i]));
    }
    return most;
}

// The drawn gap between the two along `up` (+Z): how far B's nearest point is above A's, and
// how deep they overlap (cm, 0 apart).
struct Drawn {
    float above = 0.0f;
    float overlap = 0.0f;
};

Drawn Measure(const wc::Shape& a, const float fa[16], const wc::Shape& b, const float fb[16],
              const wc::Result& r) {
    float DA[wc::kPoints][3], DB[wc::kPoints][3];
    wc::Points(a, fa, r.fix[0], DA);
    wc::Points(b, fb, r.fix[1], DB);
    Drawn d;
    float best = 1.0e9f;
    for (int i = 0; i < wc::kPieces; ++i) {
        for (int j = 0; j < wc::kPieces; ++j) {
            if (i == wc::kHandle && j == wc::kHandle) {
                continue;
            }
            float s, t, ca[3], cb[3];
            const float dist = wc::Closest(DA[i], DA[i + 1], DB[j], DB[j + 1], &s, &t, ca, cb);
            const float gap = dist - a.radius[i] - b.radius[j];
            if (gap < best) {
                best = gap;
                d.above = cb[2] - ca[2];
            }
        }
    }
    d.overlap = std::fmax(0.0f, -best);
    return d;
}

void TestClosest() {
    float s, t, c1[3], c2[3];
    const float a0[3] = {0, -10, 0}, a1[3] = {0, 10, 0}, b0[3] = {-10, 0, 5}, b1[3] = {10, 0, 5};
    float d = wc::Closest(a0, a1, b0, b1, &s, &t, c1, c2);
    Check("closest: two crossing, 5 cm apart", std::fabs(d - 5.0f) < 1e-4f &&
                                                   std::fabs(s - 0.5f) < 1e-4f &&
                                                   std::fabs(t - 0.5f) < 1e-4f);
    const float p0[3] = {0, 0, 0}, p1[3] = {10, 0, 0}, q0[3] = {0, 3, 0}, q1[3] = {10, 3, 0};
    d = wc::Closest(p0, p1, q0, q1, &s, &t, c1, c2);
    Check("closest: lying along each other", std::fabs(d - 3.0f) < 1e-4f);
    const float e0[3] = {15, 0, 0}, e1[3] = {20, 0, 0};
    d = wc::Closest(p0, p1, e0, e1, &s, &t, c1, c2);
    Check("closest: end to end", std::fabs(d - 5.0f) < 1e-4f && s == 1.0f && t == 0.0f);
}

// Every def makes a shape: from the pommel through the guard to the tip, every piece thick.
void TestShapes() {
    const w::WeaponDef defs[3] = {w::KatanaDef(0.0f), Tanto(), Spear()};
    for (const w::WeaponDef& def : defs) {
        const wc::Shape s = wc::ShapeOf(def);
        bool ordered = true, thick = true;
        for (int i = 0; i < wc::kPieces; ++i) {
            ordered = ordered && s.local[i + 1][2] > s.local[i][2];
            thick = thick && s.radius[i] > 0.0f;
        }
        char name[64];
        std::snprintf(name, sizeof(name), "shape: %s, pommel to tip", def.name);
        Check(name, ordered && thick && s.local[0][2] == def.spec.pommel &&
                        s.local[wc::kPoints - 1][2] == def.spec.tip &&
                        s.local[1][2] == def.spec.guard && s.mass > 0.0f);
    }
}

// The katana held level, pointing +Y; the tanto held level across it, pointing +X, above it.
struct Scene {
    wc::Shape katana = wc::ShapeOf(w::KatanaDef(0.0f));
    wc::Shape tanto = wc::ShapeOf(Tanto());
    float fa[16] = {};
    float fb[16] = {};
    void Place(float tantoZ, float tantoY = 10.0f) {
        const float handA[3] = {0, -30, 100}, wayA[3] = {0, 1, 0};
        MakeFrame(handA, wayA, katana.hand[2], fa);
        const float handB[3] = {-15, tantoY, tantoZ}, wayB[3] = {1, 0, 0};
        MakeFrame(handB, wayB, tanto.hand[2], fb);
    }
};

// Slowly down onto the katana: it stops on top, both give (the light tanto more), a touch.
void TestSlowTouch() {
    Scene s;
    wc::Pair pair;
    float worst = 0.0f, lowest = 1.0e9f;
    bool touched = false, clash = false, touch = false;
    wc::Result r;
    for (int step = 0; step <= 40; ++step) {
        s.Place(110.0f - 0.5f * step);
        r = pair.Update(s.fa, s.katana, 1.0f, s.fb, s.tanto, 1.0f, true, kDt, bt::kTurnLength);
        const Drawn d = Measure(s.katana, s.fa, s.tanto, s.fb, r);
        worst = std::fmax(worst, d.overlap);
        lowest = std::fmin(lowest, d.above);
        touched = touched || r.touching;
        clash = clash || r.event == wc::Event::Clash;
        touch = touch || r.event == wc::Event::Touch;
    }
    Check("slow: they meet", touched && pair.touching());
    Check("slow: never in each other", worst < 0.2f);
    Check("slow: the tanto stays above", lowest > 0.0f);
    Check("slow: a touch, not a clash", touch && !clash);
    Check("slow: the light tanto gives more", Moved(s.tanto, s.fb, r.fix[1]) >
                                                  2.0f * Moved(s.katana, s.fa, r.fix[0]) &&
                                                  Moved(s.katana, s.fa, r.fix[0]) > 0.05f);
    Check("slow: the push is reported", r.push > 5.0f && r.push < 25.0f);
    Check("slow: where along the katana", r.along > 30.0f && r.along < 50.0f);
    // Held there: the same pose gives the same, also for the second eye's repeat.
    bt::Correction before = r.fix[1];
    float change = 0.0f;
    for (int step = 0; step < 40; ++step) {
        r = pair.Update(s.fa, s.katana, 1.0f, s.fb, s.tanto, 1.0f, true, step % 2 ? 1e-4f : kDt,
                        bt::kTurnLength);
        float d[3];
        for (int k = 0; k < 3; ++k) {
            d[k] = r.fix[1].move[k] - before.move[k];
        }
        change = std::fmax(change, std::sqrt(bt::Dot(d, d)));
        before = r.fix[1];
    }
    Check("slow: still, no jitter", change < 0.01f);
    // Back up and away: it lets go and glides back to the player's hands.
    for (int step = 0; step < 60; ++step) {
        s.Place(100.0f + step);
        r = pair.Update(s.fa, s.katana, 1.0f, s.fb, s.tanto, 1.0f, true, kDt, bt::kTurnLength);
    }
    Check("slow: let go, back to the hands", !r.touching && r.push < 0.1f);
}

// A fast swing through in one image: it stops on its near side, and it is a clash.
void TestFastThrough() {
    Scene s;
    wc::Pair pair;
    s.Place(106.0f);
    wc::Result r = pair.Update(s.fa, s.katana, 1.0f, s.fb, s.tanto, 1.0f, true, kDt, bt::kTurnLength);
    Check("fast: apart at first", !r.touching);
    s.Place(95.0f);  // 11 cm down in one image (990 cm/s): the player's tanto is below now
    r = pair.Update(s.fa, s.katana, 1.0f, s.fb, s.tanto, 1.0f, true, kDt, bt::kTurnLength);
    const Drawn d = Measure(s.katana, s.fa, s.tanto, s.fb, r);
    Check("fast: held on its side", r.touching && d.above > 0.0f && d.overlap < 0.2f);
    Check("fast: a clash", r.event == wc::Event::Clash && r.speed >= wc::kClash);
    // Kept there while the player holds it through.
    bool kept = true;
    for (int step = 0; step < 10; ++step) {
        r = pair.Update(s.fa, s.katana, 1.0f, s.fb, s.tanto, 1.0f, true, kDt, bt::kTurnLength);
        const Drawn e = Measure(s.katana, s.fa, s.tanto, s.fb, r);
        kept = kept && r.touching && e.above > 0.0f && e.overlap < 0.2f && r.event == wc::Event::None;
    }
    Check("fast: stays on its side, one clash", kept);
    // From the other side, the same: the katana from below swung up through the tanto.
    wc::Pair other;
    s.Place(94.0f);
    r = other.Update(s.fa, s.katana, 1.0f, s.fb, s.tanto, 1.0f, true, kDt, bt::kTurnLength);
    s.Place(105.0f);
    r = other.Update(s.fa, s.katana, 1.0f, s.fb, s.tanto, 1.0f, true, kDt, bt::kTurnLength);
    const Drawn e = Measure(s.katana, s.fa, s.tanto, s.fb, r);
    Check("fast: from below, held below", r.touching && e.above < 0.0f && e.overlap < 0.2f);
}

// Pushed far through: they pass, glide there, and stop again from the new side.
void TestLetThrough() {
    Scene s;
    wc::Pair pair;
    bool through = false;
    wc::Result r;
    for (int step = 0; step <= 50; ++step) {
        s.Place(106.0f - step);
        r = pair.Update(s.fa, s.katana, 1.0f, s.fb, s.tanto, 1.0f, true, kDt, bt::kTurnLength);
        through = through || r.event == wc::Event::Through;
    }
    Check("through: let pass when pushed too far", through && pair.through() == 1 && !r.touching);
    for (int step = 0; step < 90; ++step) {
        r = pair.Update(s.fa, s.katana, 1.0f, s.fb, s.tanto, 1.0f, true, kDt, bt::kTurnLength);
    }
    Check("through: glides to the hands", r.push < 0.1f && !pair.passing());
    // Back up from below: now it stops below.
    float worst = 0.0f;
    bool below = true;
    for (int step = 0; step <= 30; ++step) {
        s.Place(56.0f + 2.0f * step);
        r = pair.Update(s.fa, s.katana, 1.0f, s.fb, s.tanto, 1.0f, true, kDt, bt::kTurnLength);
        const Drawn d = Measure(s.katana, s.fa, s.tanto, s.fb, r);
        if (r.touching) {
            worst = std::fmax(worst, d.overlap);
            below = below && d.above < 0.0f;
        }
    }
    Check("through: stops again, from its new side", r.touching && below && worst < 0.2f);
}

// Taken across the other: not stopped until they are apart; then stopped again.
void TestBeganInside() {
    Scene s;
    wc::Pair pair;
    s.Place(100.0f);
    wc::Result r = pair.Update(s.fa, s.katana, 1.0f, s.fb, s.tanto, 1.0f, true, kDt, bt::kTurnLength);
    Check("began in: not stopped", !r.touching && r.push < 1e-4f && pair.passing() && pair.started() == 1);
    for (int step = 1; step <= 10; ++step) {
        s.Place(100.0f + step);
        r = pair.Update(s.fa, s.katana, 1.0f, s.fb, s.tanto, 1.0f, true, kDt, bt::kTurnLength);
    }
    Check("began in: free once apart", !pair.passing());
    for (int step = 1; step <= 12; ++step) {
        s.Place(110.0f - step);
        r = pair.Update(s.fa, s.katana, 1.0f, s.fb, s.tanto, 1.0f, true, kDt, bt::kTurnLength);
    }
    Check("began in: stops after", r.touching);
}

// Not active (one not in a hand, the switch off): nothing, and a stop glides away.
void TestInactive() {
    Scene s;
    wc::Pair pair;
    s.Place(106.0f);
    pair.Update(s.fa, s.katana, 1.0f, s.fb, s.tanto, 1.0f, true, kDt, bt::kTurnLength);
    s.Place(100.0f);
    wc::Result r = pair.Update(s.fa, s.katana, 1.0f, s.fb, s.tanto, 1.0f, true, kDt, bt::kTurnLength);
    Check("inactive: touching first", r.touching);
    for (int step = 0; step < 60; ++step) {
        r = pair.Update(s.fa, s.katana, 1.0f, s.fb, s.tanto, 1.0f, false, kDt, bt::kTurnLength);
    }
    Check("inactive: nothing", !r.touching && r.event == wc::Event::None && r.push < 0.01f);
}

// Two hands: one weapon in both is no pair; its support hand's forearm never stops it; and a
// weapon held in two hands is firmer against the other.
void TestTwoHands() {
    Check("two hands: one weapon is no pair", !wc::Collides(1, 1) && !wc::Collides(-1, 0) &&
                                                  wc::Collides(0, 1) && wc::Collides(1, 0));
    const bool fresh[2] = {true, true};
    wc::ArmStops a = wc::ArmStopsFor(1, false, 0, fresh);
    Check("two hands: the support forearm is no stop",
          !a.forearm[0] && !a.forearm[1] && a.upperArm[0] && a.upperArm[1]);
    a = wc::ArmStopsFor(0, false, 1, fresh);
    Check("two hands: either hand first", !a.forearm[0] && !a.forearm[1]);
    a = wc::ArmStopsFor(1, false, -1, fresh);
    Check("one hand: the other forearm stops it", a.forearm[0] && !a.forearm[1]);
    a = wc::ArmStopsFor(0, true, -1, fresh);
    Check("reverse: not its own upper arm", !a.upperArm[0] && a.upperArm[1] && a.forearm[1]);
    const bool stale[2] = {false, true};
    a = wc::ArmStopsFor(1, false, -1, stale);
    Check("an arm not posed lately stops nothing", !a.forearm[0] && !a.upperArm[0]);
    // Two katanas, the first in two hands: it gives less.
    Scene s;
    s.tanto = s.katana;
    float handB[3] = {-40, 10, 106}, wayB[3] = {1, 0, 0};
    wc::Pair pair;
    wc::Result r;
    for (int step = 0; step <= 12; ++step) {
        s.Place(106.0f);
        handB[2] = 106.0f - step;
        MakeFrame(handB, wayB, s.tanto.hand[2], s.fb);
        r = pair.Update(s.fa, s.katana, 2.0f, s.fb, s.tanto, 1.0f, true, kDt, bt::kTurnLength);
    }
    Check("two hands: firmer", r.touching && Moved(s.katana, s.fa, r.fix[0]) <
                                                 0.8f * Moved(s.tanto, s.fb, r.fix[1]));
}

// Jin standing at the origin, facing +X, his hips at 100 cm and his chest at 140.
sb::Joints Standing() {
    sb::Joints j;
    j.torso = true;
    const float hips[3] = {0, 0, 100}, chest[3] = {0, 0, 140};
    std::memcpy(j.hips, hips, sizeof(hips));
    std::memcpy(j.chest, chest, sizeof(chest));
    j.legs = true;
    for (int side = 0; side < 2; ++side) {
        const float y = side == 0 ? 10.0f : -10.0f;
        const float leg[3][3] = {{0, y, 95}, {2, y, 50}, {0, y, 8}};
        std::memcpy(j.leg[side], leg, sizeof(leg));
    }
    return j;
}

// The body stop for every def: held level in front of him, moved into his belly, it stops.
void TestBodyEveryDef() {
    const w::WeaponDef defs[3] = {w::KatanaDef(0.0f), Tanto(), Spear()};
    for (const w::WeaponDef& def : defs) {
        sb::Capsule caps[sb::kMostCapsules];
        sb::Build(Standing(), caps);
        const sb::Shape shape = hb::BodyShape(def.spec);
        sb::Stopper stopper;
        const float way[3] = {0, 1, 0};
        float worst = 0.0f, sword[16];
        bool touched = false;
        for (int step = 0; step <= 40; ++step) {
            const float hand[3] = {40.0f - step, -35.0f, 115.0f};
            MakeFrame(hand, way, shape.hand[2], sword);
            const bt::Correction fix = stopper.Update(sword, shape, caps, sb::kMostCapsules, nullptr,
                                                      0, true, kDt, bt::kTurnLength);
            float pivot[3];
            bt::ToWorld(shape.hand, sword, pivot);
            for (int i = 0; i < sb::kSamples; ++i) {
                float p[3], q[3];
                bt::ToWorld(shape.local[i], sword, p);
                bt::Place(fix, pivot, p, q);
                for (int c = 0; c < sb::kMostCapsules; ++c) {
                    if (sb::Present(caps[c])) {
                        worst = std::fmax(worst, caps[c].radius + shape.radius[i] - sb::FromAxis(q, caps[c]));
                    }
                }
            }
            touched = touched || stopper.touching();
        }
        char name[96];
        std::snprintf(name, sizeof(name), "body: %s stops at Jin's belly", def.name);
        Check(name, touched && worst < 0.2f);
    }
}

void TestLog() {
    char text[160];
    wc::Format(text, sizeof(text), "the katana", "the tanto", 42.2f, 1.84f, true);
    Check("log: the line", std::strcmp(text, "collide: the katana x the tanto at 42 cm along, push 1.8 cm, clash") == 0);
    wc::Format(text, sizeof(text), "the tanto", "a spear", 7.0f, 0.3f, false);
    Check("log: a touch", std::strcmp(text, "collide: the tanto x a spear at 7 cm along, push 0.3 cm, touch") == 0);
    wc::Gate gate(250);
    Check("log: rate-limited", gate.Allow(1000) && !gate.Allow(1100) && !gate.Allow(1249) &&
                                   gate.Allow(1250) && gate.TakeHeld() == 2);
}

// The guard surfaces (hand-to-hand H2): the nearest of those that met an attack meets it, among
// the blade, a held guard and both forearms; one that did not meet never does.
void TestPickGuard() {
    using K = wc::GuardKind;
    wc::GuardHit hits[4] = {{K::Blade, -1, true, 22.0f},
                            {K::Scabbard, -1, true, 40.0f},
                            {K::Forearm, 0, true, 12.0f},
                            {K::Forearm, 1, true, 18.0f}};
    Check("guards: the nearest of four (the left forearm)", wc::PickGuard(hits, 4) == 2);
    hits[2].met = false;
    Check("guards: one that did not meet never does", wc::PickGuard(hits, 4) == 3);
    hits[0].distance = 9.0f;
    Check("guards: the blade nearer than the arms keeps it", wc::PickGuard(hits, 4) == 0);
    hits[3].distance = 9.0f;
    Check("guards: a tie goes to the blade (listed first)", wc::PickGuard(hits, 4) == 0);
    for (wc::GuardHit& h : hits) {
        h.met = false;
    }
    Check("guards: none met", wc::PickGuard(hits, 4) == -1);
    hits[1].met = true;
    hits[1].distance = NAN;
    Check("guards: an unreadable distance never meets", wc::PickGuard(hits, 4) == -1);
    Check("guards: the names", std::strcmp(wc::GuardKindName(K::Forearm), "a forearm") == 0 &&
                                   std::strcmp(wc::GuardKindName(K::Blade), "the blade") == 0);
}

// --- A shield's face (2026-12-17, the owner: "You can slowly pass the katana through it") -----------
// A shield in the xz plane, its +Y toward +y; the blade comes from -y (its outer side).
namespace plate {
constexpr float kShieldFrame[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

wc::Shape Held(bool tall) {
    weapon::WeaponDef d;
    d.name = "a shield";
    d.spec = hb::Katana(0.0f);
    d.spec.curved = false;
    const float half = tall ? 41.5f : 31.0f;
    d.spec.pommel = -half;
    d.spec.tip = half;
    d.spec.hand = 0.0f;
    d.spec.mass = 1.3f;
    d.collision.build = collisionlayer::Build::Shield;
    d.collision.width = 2.0f * half;
    if (tall) {
        d.collision.guardHigh = 63.0f;
        d.collision.guardWide = 35.0f;
    }
    return collisionlayer::PairView(collisionlayer::ColliderOf(d));
}

// How far the drawn blade has any place past the face it came from (cm past the board's middle, over
// its outline, the board as drawn); below 0: none.
float Past(const wc::Shape& blade, const float frame[16], const bt::Correction& fix, const wc::Shape& shield,
           const bt::Correction& shieldFix, float from) {
    float board[16], drawn[wc::kPoints][3], local[wc::kPoints][3];
    wc::FrameWith(shield, kShieldFrame, shieldFix, board);
    wc::Points(blade, frame, fix, drawn);
    for (int i = 0; i < wc::kPoints; ++i) wc::LocalIn(drawn[i], board, local[i]);
    const wc::PlateHit h = wc::FaceOf(local, blade, shield.plate, from, board);
    return h.piece < 0 ? -1.0e9f : -(h.gap + h.radius);
}

// Pushes a blade at `cmS` along `way` from `hand` for `cm`; true while the drawn one never gets past the
// middle of the board. `most`: the farthest it was held from the hand.
struct Run {
    bool kept = true;
    bool touched = false;
    int through = 0;
    float most = 0.0f;
    bool clash = false;
};
Run Push(const wc::Shape& blade, const wc::Shape& shield, const float hand[3], const float along[3], const float way[3],
         float cmS, float cm, float from = -1.0f) {
    wc::Pair pair;
    Run out;
    const float step = cmS * kDt;
    for (float gone = 0.0f; gone <= cm; gone += step) {
        const float at[3] = {hand[0] + way[0] * gone, hand[1] + way[1] * gone, hand[2] + way[2] * gone};
        float frame[16];
        MakeFrame(at, along, blade.hand[2], frame);
        const wc::Result r = pair.Update(frame, blade, 1.0f, kShieldFrame, shield, 1.0f, true, kDt, bt::kTurnLength);
        out.touched = out.touched || r.touching;
        out.clash = out.clash || r.event == wc::Event::Clash;
        out.through += r.event == wc::Event::Through ? 1 : 0;
        out.most = std::fmax(out.most, r.push);
        if (Past(blade, frame, r.fix[0], shield, r.fix[1], from) > 0.05f) out.kept = false;
    }
    return out;
}

void Test() {
    const wc::Shape katana = wc::ShapeOf(hb::Katana(0.0f));
    for (const bool tall : {false, true}) {
        const wc::Shape held = Held(tall);
        const wc::Shape his = shieldstop::ShapeOf(held.plate);  // an enemy's: it does not move
        for (const wc::Shape* shield : {&held, &his}) {
            const bool own = shield == &held;
            char name[120];
            const auto say = [&](const char* what) {
                std::snprintf(name, sizeof(name), "%s, %s shield: %s", tall ? "tall" : "round", own ? "his own" : "an enemy's",
                              what);
                return name;
            };
            Check(say("a plate"), shield->plate.on && shield->plate.round == !tall);
            const float into[3] = {0, 1, 0};
            for (const float cmS : {5.0f, 40.0f, 300.0f, 1500.0f, 4000.0f}) {
                // Flat along its long side, flat across it, and the point first: the slow ones went through.
                const float hands[3][3] = {{0, -20, -45}, {-45, -20, 5}, {3, -110, 4}};
                const float ways[3][3] = {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}};
                for (int k = 0; k < 3; ++k) {
                    const float start = k == 2 ? 10.0f : 0.0f;
                    const float hand[3] = {hands[k][0], hands[k][1] + start, hands[k][2]};
                    const Run r = Push(katana, *shield, hand, ways[k], into, cmS, 50.0f);
                    char what[96];
                    std::snprintf(what, sizeof(what), "%s at %.0f cm/s stays on its side (%.1f cm held)",
                                  k == 0 ? "a flat blade" : k == 1 ? "a blade across" : "a point", cmS, r.most);
                    Check(say(what), r.touched && r.kept && r.through == 0);
                    if (cmS < 100.0f) Check(say("slow: no clash"), !r.clash);
                }
            }
            // From the inner side as well.
            const float back[3] = {0, 20, -45}, up[3] = {0, 0, 1}, out[3] = {0, -1, 0};
            Check(say("the other way too"), Push(katana, *shield, back, up, out, 20.0f, 50.0f, 1.0f).kept);
            // Round it: beside the rim, past it, and in behind. It never meets the face.
            wc::Pair pair;
            bool held1 = false, behind = true;
            const float beside = shield->plate.halfX + 12.0f;
            float frame[16];
            const auto at = [&](float x, float y) {
                const float hand[3] = {x, y, -45.0f};
                MakeFrame(hand, up, katana.hand[2], frame);
                return pair.Update(frame, katana, 1.0f, kShieldFrame, *shield, 1.0f, true, kDt, bt::kTurnLength);
            };
            for (float y = -20.0f; y <= 25.0f; y += 3.0f) held1 = at(beside, y).touching || held1;
            for (float x = beside; x >= 0.0f; x -= 3.0f) held1 = at(x, 25.0f).touching || held1;
            Check(say("round the rim it is free"), !held1);
            // And behind it, it is stopped from there.
            wc::Result r;
            for (float y = 25.0f; y >= -20.0f; y -= 1.0f) {
                r = at(0.0f, y);
                behind = behind && Past(katana, frame, r.fix[0], *shield, r.fix[1], 1.0f) <= 0.05f;
            }
            Check(say("and held from behind"), behind && r.touching);
            // A fast one round it in one image is free too.
            wc::Pair fast;
            const float a[3] = {beside, -10.0f, -45.0f}, b[3] = {shield->plate.halfX - 6.0f, 22.0f, -45.0f};
            MakeFrame(a, up, katana.hand[2], frame);
            fast.Update(frame, katana, 1.0f, kShieldFrame, *shield, 1.0f, true, kDt, bt::kTurnLength);
            MakeFrame(b, up, katana.hand[2], frame);
            Check(say("a fast cut round it lands"),
                  !fast.Update(frame, katana, 1.0f, kShieldFrame, *shield, 1.0f, true, kDt, bt::kTurnLength).touching);
            // Edge on into the rim: a blade square to the board stops there.
            wc::Pair edge;
            bool rim = true, met = false;
            for (float x = beside; x >= shield->plate.halfX - 20.0f; x -= 1.0f) {
                const float hand[3] = {x, -40.0f, 0.0f};
                MakeFrame(hand, into, katana.hand[2], frame);
                r = edge.Update(frame, katana, 1.0f, kShieldFrame, *shield, 1.0f, true, kDt, bt::kTurnLength);
                met = met || r.touching;
                float board[16], drawn[wc::kPoints][3], local[wc::kPoints][3];
                wc::FrameWith(*shield, kShieldFrame, r.fix[1], board);
                wc::Points(katana, frame, r.fix[0], drawn);
                for (int i = 0; i < wc::kPoints; ++i) wc::LocalIn(drawn[i], board, local[i]);
                rim = rim && !(wc::RimOf(local, katana, shield->plate, board).gap < -0.2f);
            }
            Check(say("edge on, the rim stops it"), met && rim);
            // Too far from the hand: let through once, and stopped again when apart.
            const float hand[3] = {0, -20, -45};
            const Run far = Push(katana, *shield, hand, up, into, 100.0f, 260.0f);
            Check(say("let through past `most`"), far.through == 1);
        }
        // An enemy's does not give; the player's own shares the push.
        const float hand[3] = {0, -20, -45}, up[3] = {0, 0, 1};
        float frame[16];
        wc::Pair pair, pairHis;
        wc::Result r, rHis;
        for (float y = -20.0f; y <= 10.0f; y += 1.0f) {
            const float at[3] = {hand[0], y, hand[2]};
            MakeFrame(at, up, katana.hand[2], frame);
            r = pair.Update(frame, katana, 1.0f, kShieldFrame, held, 1.0f, true, kDt, bt::kTurnLength);
            rHis = pairHis.Update(frame, katana, 1.0f, kShieldFrame, his, 1.0f, true, kDt, bt::kTurnLength);
        }
        Check("an enemy's shield is not moved", Moved(his, kShieldFrame, rHis.fix[1]) < 1e-3f);
        Check("his own gives a little", Moved(held, kShieldFrame, r.fix[1]) > 1.0f);
        // The swing's blade: the stop taken back is the player's own.
        float drawn[wc::kPoints][3], player[wc::kPoints][3], back[3], worst = 0.0f;
        wc::Points(katana, frame, rHis.fix[0], drawn);
        wc::Points(katana, frame, bt::Correction(), player);
        for (int i = 0; i < wc::kPoints; ++i) {
            shieldstop::Unstopped(rHis.fix[0], rHis.pivot[0], drawn[i], back);
            worst = std::fmax(worst, bt::Distance(back, player[i]));
        }
        Check("the stop taken back is the player's blade", worst < 0.01f && Moved(katana, frame, rHis.fix[0]) > 3.0f);
    }
    // What it was: the strips alone let a slow blade lying along them through, and never said so (no
    // `let through`).
    wc::Shape strips = Held(false);
    strips.plate.on = false;
    const float into[3] = {0, 1, 0}, up[3] = {0, 0, 1}, flat[3] = {0, -20, -45};
    const wc::Shape katana2 = wc::ShapeOf(hb::Katana(0.0f));
    const Run b = Push(katana2, strips, flat, up, into, 20.0f, 30.0f);
    Check("before: a slow blade along the strips went through", b.touched && !b.kept && b.through == 0);
    // The box and the words.
    const shieldstop::Config none = shieldstop::Parse(false, ""), words = shieldstop::Parse(true, "low 1 most 40 face -3 thick 4"),
                             low0 = shieldstop::Parse(true, "low 0 broken 0 hold 2");
    Check("shield_stop: no file is off, an empty one on", !none.on && shieldstop::Parse(true, "").on &&
                                                             !shieldstop::Parse(true, "off").on);
    Check("shield_stop: his guard down, the wood stops a swing too", none.low && none.broken &&
              shieldstop::Holds(none, false, false, 900.0f) && shieldstop::Holds(words, false, false, 900.0f));
    Check("shield_stop: `low 0`, a swing goes by and a slow blade does not",
          !low0.low && !low0.broken && low0.hold == 2.0f && !shieldstop::Holds(low0, false, false, 900.0f) &&
              shieldstop::Holds(low0, false, false, 100.0f) && shieldstop::Holds(low0, true, false, 900.0f) &&
              shieldstop::Holds(low0, false, true, 900.0f));
    Check("shield_stop: let go by the hand or the time", !shieldstop::Over(none, 44.0f, 0.9f) &&
              shieldstop::Over(none, 46.0f, 0.0f) && shieldstop::Over(none, 5.0f, 1.1f));
    Check("shield_stop: its words", words.low && words.most == 40.0f && words.face == -3.0f && words.thick == 4.0f);
    wc::Plate p;
    const float low[3] = {-31, -8, -31}, high[3] = {31, 4, 31}, lowTall[3] = {-63, -9, -41}, highTall[3] = {63, 5, 42},
                bad[3] = {25, -8, -31};
    Check("shield_stop: a round one's plate", shieldstop::PlateOf(low, high, words, &p) && p.round && p.y == -3.0f &&
                                                  p.halfX == 31.0f);
    Check("shield_stop: a tall one's", shieldstop::PlateOf(lowTall, highTall, shieldstop::Config(), &p) && !p.round &&
                                           p.halfX == 63.0f && std::fabs(p.y + 5.5f) < 1e-4f);
    // What meets the board first: straight through it, and round it (the tall one's, 126 by 83 cm).
    wc::Plate tall;
    Check("shield_stop: the tall one's measures", shieldstop::MeasuredPlate(18, shieldstop::Config(), &tall) && !tall.round &&
              tall.halfX == 63.0f && tall.halfZ == 41.5f && tall.y == -7.0f);
    Check("shield_stop: the round one's, and no other's", shieldstop::MeasuredPlate(17, shieldstop::Config(), &p) && p.round &&
              !shieldstop::MeasuredPlate(49, shieldstop::Config(), &p));
    const float hand[3] = {10, -70, 0}, body[3] = {0, 30, 10}, over[3] = {95, -10, 0}, side[3] = {0, 30, 60},
                front[3] = {5, -20, 30}, past[3] = {0, -20, 70};
    Check("shield_stop: the board is met before the man behind it", shieldstop::Crosses(tall, hand, body));
    Check("shield_stop: round its side it is not", !shieldstop::Crosses(tall, over, body) && !shieldstop::Crosses(tall, front, hand) &&
              !shieldstop::Crosses(tall, past, side));
    Check("shield_stop: not a sword's box", !shieldstop::PlateOf(bad, high, words, &p));
}
}  // namespace plate

}  // namespace

int main() {
    plate::Test();
    TestClosest();
    TestShapes();
    TestSlowTouch();
    TestFastThrough();
    TestLetThrough();
    TestBeganInside();
    TestInactive();
    TestTwoHands();
    TestBodyEveryDef();
    TestLog();
    TestPickGuard();
    std::printf("weapon_collide_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
