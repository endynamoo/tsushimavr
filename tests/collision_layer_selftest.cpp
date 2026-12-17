// Offline checks for the collision layer class (src/game/CollisionLayer.h,
// docs/COLLISION-LAYER-AUDIT.md): one collider per weapon, built from its def, read by every layer.
//
// The golden check first: the katana's feel is tuned in the headset, so for the katana (every slide
// of its hilt, both hands, both grips, the curve), the tanto (tanto.txt's numbers) and every enemy
// row, the views must equal today's shapes BIT FOR BIT. Today's shapes are frozen here (the
// formulas as they were in HeldBlade.h, WeaponCollide.h and ForeignWeapon.h on 85fb4f50), and the
// pair solver as it was (tests/golden/weapon_collide_before.h) runs beside today's on the katana
// and the tanto. Then: the real shapes (C4), the lying capsules, the clash's materials.
//
//   build\bin\collision_layer_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/CollisionLayer.h"
#include "game/ForeignWeapon.h"
#include "golden/weapon_collide_before.h"

using namespace tsv;
namespace cl = tsv::collisionlayer;
namespace hb = tsv::heldblade;
namespace bt = tsv::bladetouch;
namespace sb = tsv::swordbody;
namespace wc = tsv::weaponcollide;
namespace wb = tsv::weaponcollide_before;
namespace fw = tsv::foreignweapon;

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

// --- Today's shapes, frozen (85fb4f50) -----------------------------------------------------------
constexpr float kBladeAt[2] = {(35.0f - 9.0f) / (85.0f - 9.0f), (60.0f - 9.0f) / (85.0f - 9.0f)};

bt::Shape TouchBefore(const hb::Spec& s) {
    bt::Shape shape;
    const float z[bt::kPoints] = {s.pommel, s.hand, s.guard, s.guard + (s.tip - s.guard) * kBladeAt[0],
                                  s.guard + (s.tip - s.guard) * kBladeAt[1], s.tip};
    const float r[bt::kPoints] = {s.pommelRadius, s.handRadius, s.guardRadius, s.bladeRadius, s.bladeRadius, s.tipRadius};
    for (int i = 0; i < bt::kPoints; ++i) {
        shape.local[i][2] = z[i];
        shape.radius[i] = r[i];
    }
    return shape;
}

sb::Shape BodyBefore(const hb::Spec& s) {
    sb::Shape shape;
    for (int i = 0; i < sb::kSamples; ++i) {
        shape.local[i][2] = s.guard + (s.tip - s.guard) * static_cast<float>(i) / (sb::kSamples - 1);
        shape.radius[i] = i == 0 ? s.guardRadius : i == sb::kSamples - 1 ? s.tipRadius : s.bladeRadius;
    }
    shape.hand[2] = s.hand;
    shape.most = sb::kMost * std::fmax(1.0f, (s.tip - s.guard) / (sb::kTo - sb::kFrom));
    return shape;
}

sb::Shape BodyShapeOfBefore(const fw::Foreign& f) {
    if (!f.pole) {
        return BodyBefore(f.def.spec);
    }
    const hb::Spec& s = f.def.spec;
    sb::Shape shape;
    const float from = s.pommel, to = s.tip;
    for (int i = 0; i < sb::kSamples; ++i) {
        const float z = from + (to - from) * static_cast<float>(i) / (sb::kSamples - 1);
        shape.local[i][2] = z;
        const bool head = std::isfinite(f.def.headFrom) && z >= f.def.headFrom;
        shape.radius[i] = i == sb::kSamples - 1 ? s.tipRadius : head ? s.bladeRadius : 2.0f;
    }
    shape.hand[2] = s.hand;
    shape.most = sb::kMost * std::fmax(1.0f, (to - from) / (sb::kTo - sb::kFrom));
    return shape;
}

wb::Shape PairBefore(const hb::Spec& s) { return wb::ShapeOf(s); }

// Bit for bit: every float's bytes.
template <typename T>
bool Same(const T& a, const T& b) {
    return std::memcmp(&a, &b, sizeof(T)) == 0;
}

bool SamePair(const wc::Shape& now, const wb::Shape& before) {
    return std::memcmp(now.local, before.local, sizeof(before.local)) == 0 &&
           std::memcmp(now.radius, before.radius, sizeof(before.radius)) == 0 &&
           std::memcmp(now.hand, before.hand, sizeof(before.hand)) == 0 &&
           std::memcmp(&now.mass, &before.mass, sizeof(float)) == 0 && now.strips == 1 && now.stripX[0] == 0.0f;
}

// The katana's curve, as the game side adds it to every shape (a made-up radius and level).
void Curve(float local[][3], int n, float hand[3]) {
    for (int i = 0; i < n; ++i) {
        local[i][1] = nativedraw::CurveY(local[i][2], 950.0f, 1.0f);
    }
    if (hand) {
        hand[1] = nativedraw::CurveY(hand[2], 950.0f, 1.0f);
    }
}

void GoldenOne(const char* what, const hb::Spec& s, const cl::Collider& c) {
    char name[160];
    bt::Shape t = cl::TouchView(c), tb = TouchBefore(s);
    std::snprintf(name, sizeof(name), "golden: %s: the world's view", what);
    Check(name, Same(t, tb));
    sb::Shape b = cl::BodyView(c), bb = BodyBefore(s);
    std::snprintf(name, sizeof(name), "golden: %s: the body's view", what);
    Check(name, Same(b, bb));
    const wc::Shape p = cl::PairView(c);
    std::snprintf(name, sizeof(name), "golden: %s: the pair's view", what);
    Check(name, SamePair(p, PairBefore(s)));
    if (s.curved) {
        Curve(t.local, bt::kPoints, nullptr);
        Curve(tb.local, bt::kPoints, nullptr);
        Curve(b.local, sb::kSamples, b.hand);
        Curve(bb.local, sb::kSamples, bb.hand);
        wc::Shape pc = p;
        wb::Shape pbc = PairBefore(s);
        Curve(pc.local, wc::kPoints, pc.hand);
        Curve(pbc.local, wb::kPoints, pbc.hand);
        std::snprintf(name, sizeof(name), "golden: %s: curved, every view", what);
        Check(name, Same(t, tb) && Same(b, bb) && SamePair(pc, pbc));
    }
}

void TestGoldenKatana() {
    int cases = 0;
    for (float slide = hilt::kLowest; slide <= 0.0f + 1e-4f; slide += 0.5f) {
        for (int side = 0; side < 2; ++side) {
            for (int g = 0; g < 2; ++g) {
                hb::Spec s = hb::InHand(hb::Katana(slide), side, g == 0 ? dualwield::Grip::Forward : dualwield::Grip::Reverse);
                s.roll = g == 1 ? 30.0f : 0.0f;
                char what[96];
                std::snprintf(what, sizeof(what), "the katana slid %.1f, %s hand, %s", slide, side ? "right" : "left",
                              g ? "reverse" : "forward");
                GoldenOne(what, s, cl::ColliderOf(s, "the katana"));
                ++cases;
            }
        }
        const weapon::WeaponDef d = weapon::KatanaDef(slide);
        GoldenOne("KatanaDef", d.spec, cl::ColliderOf(d));
    }
    // The exact slide ends too.
    for (const float slide : {hilt::kLowest, 0.0f}) {
        const hb::Spec s = hb::Katana(slide);
        GoldenOne("the katana at its slide's end", s, cl::ColliderOf(s, "the katana"));
    }
    Check("golden: the katana: many cases", cases >= 4 * 30);
    const cl::Collider c = cl::ColliderOf(hb::Katana(0.0f), "the katana");
    Check("the katana: a blade, all layers, steel", c.build == cl::Build::Blade && c.layers == cl::kAll &&
                                                        c.material == cl::Material::Steel && !c.Face() && !c.FatHead());
    Check("the katana: its name", std::strcmp(cl::NameOf(c), "the katana") == 0);
    Check("the katana: a sword's recoil", cl::RecoilClass(c) == recoil::Weapon::Sword);
}

void TestGoldenTanto() {
    const float handles[] = {tanto::kHandleEnd * 0.5f, -4.7f, -6.0f, NAN};
    const float lengths[] = {tanto::kTipEnd, 36.1f, 22.0f, NAN};
    const float grips[] = {tanto::kGripDefault, 0.0f, 4.0f};
    const float masses[] = {tanto::kWeightDefault, 0.5f, NAN};
    int n = 0;
    for (float h : handles) {
        for (float l : lengths) {
            for (float g : grips) {
                for (float m : masses) {
                    for (int side = 0; side < 2; ++side) {
                        for (int way = 0; way < 2; ++way) {
                            const weapon::WeaponDef d = weapon::TantoDef(h, l, g, m);
                            const hb::Spec s =
                                hb::InHand(d.spec, side, way ? dualwield::Grip::Reverse : dualwield::Grip::Forward);
                            GoldenOne("the tanto", s, cl::ColliderOf(s, "the tanto"));
                            GoldenOne("TantoDef", d.spec, cl::ColliderOf(d));
                            ++n;
                        }
                    }
                }
            }
        }
    }
    Check("golden: the tanto: many cases", n > 100);
    Check("the tanto: its name", std::strcmp(cl::NameOf(cl::ColliderOf(weapon::TantoDef(-4.7f, 36.1f, 2.5f, 0.35f))),
                                             "the tanto") == 0);
}

// Every enemy row, at boxes seen (research 1.2, bout 308) and odd ones.
struct Box {
    float low, high;
};

void TestGoldenEnemy() {
    const Box swords[] = {{-22.0f, 85.0f}, {-14.0f, 95.0f}, {-40.0f, 70.0f}, {-5.0f, 60.0f}};
    const Box longs[] = {{-115.0f, 140.0f}, {-22.0f, 165.0f}, {-20.0f, 163.0f}, {-30.0f, 60.0f}, {-60.0f, 195.0f}};
    const Box shields[] = {{-31.0f, 31.0f}, {-41.0f, 42.0f}, {-17.0f, 17.0f}, {-20.0f, 60.0f}};
    int made = 0;
    for (const fw::ClassSpec& row : fw::kClasses) {
        const bool shield = fw::IsShield(row.type), isLong = fw::IsLong(row.type);
        const Box* boxes = shield ? shields : isLong ? longs : swords;
        const int count = shield ? 4 : isLong ? 5 : 4;
        for (int i = 0; i < count; ++i) {
            for (int flip = 0; flip < 2; ++flip) {
                const fw::Foreign f = fw::Make(row.type, boxes[i].low, boxes[i].high, 0.0f, 0.0f, 0.0f, NAN, flip == 1);
                if (!f.ok) {
                    continue;
                }
                ++made;
                char what[128];
                std::snprintf(what, sizeof(what), "%s (type %d) %.0f to %.0f%s", row.name, row.type, boxes[i].low,
                              boxes[i].high, flip ? ", head low" : "");
                // Today's shapes: without C4's (no_weapon_collide.txt), every row; with them, every
                // row but a heavy's head and a shield's face.
                for (int shaped = 0; shaped < 2; ++shaped) {
                    const cl::Collider c = cl::ColliderOf(f.def, shaped == 1);
                    const bool changes = shaped == 1 && (c.FatHead() || c.Face());
                    char name[200];
                    std::snprintf(name, sizeof(name), "golden: %s%s: the body's view as BodyShapeOf", what,
                                  shaped ? "" : ", today's shapes");
                    const sb::Shape b = cl::BodyView(c), bb = BodyShapeOfBefore(f);
                    Check(name, changes ? !Same(b, bb) : Same(b, bb));
                    std::snprintf(name, sizeof(name), "golden: %s%s: the world's view", what, shaped ? "" : ", today's shapes");
                    const bt::Shape t = cl::TouchView(c), tb = TouchBefore(f.def.spec);
                    Check(name, changes ? !Same(t, tb) : Same(t, tb));
                    std::snprintf(name, sizeof(name), "golden: %s%s: the pair's view", what, shaped ? "" : ", today's shapes");
                    Check(name, changes != SamePair(cl::PairView(c), PairBefore(f.def.spec)));
                    std::snprintf(name, sizeof(name), "%s: BodyShapeOf is the collider's", what);
                    if (shaped == 1) {
                        Check(name, Same(fw::BodyShapeOf(f), b));
                    }
                }
            }
        }
    }
    Check("golden: every row made at least once", made >= 30);
}

// --- The pair solver as it was, beside today's -------------------------------------------------------
void MakeFrame(const float hand[3], const float way[3], float handZ, float out[16]) {
    float other[3] = {0.0f, 0.0f, 1.0f};
    if (std::fabs(way[2]) > 0.9f) {
        other[0] = 1.0f;
        other[2] = 0.0f;
    }
    float x[3], y[3];
    bt::Cross(other, way, x);
    const float size = std::sqrt(bt::Dot(x, x));
    for (int k = 0; k < 3; ++k) x[k] /= size;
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

void TestPairBitForBit() {
    const hb::Spec katana = hb::InHand(hb::Katana(-3.0f), 1, dualwield::Grip::Forward);
    const hb::Spec tanto = hb::InHand(weapon::TantoDef(-4.7f, 36.1f, 2.5f, 0.35f).spec, 0, dualwield::Grip::Reverse);
    wc::Shape a = cl::PairView(cl::ColliderOf(katana, "the katana"));
    wc::Shape b = cl::PairView(cl::ColliderOf(tanto, "the tanto"));
    wb::Shape a0 = wb::ShapeOf(katana), b0 = wb::ShapeOf(tanto);
    Curve(a.local, wc::kPoints, a.hand);
    Curve(a0.local, wb::kPoints, a0.hand);
    wc::Pair now;
    wb::Pair before;
    bool same = true, clashed = false, through = false, touched = false;
    // A scripted bout: the tanto held still across, the katana swung into it slowly, then fast,
    // then through it far, then back; a hand jump; inactive images; two hands on the katana.
    for (int image = 0; image < 600; ++image) {
        const float t = image / 90.0f;
        const float swing = image < 200 ? 0.3f * std::sin(t * 2.0f) : image < 400 ? 1.4f * std::sin(t * 9.0f)
                                                                                   : 2.5f * std::sin(t * 5.0f);
        const float handA[3] = {30.0f, -10.0f + 20.0f * swing, 120.0f};
        const float wayA[3] = {std::cos(swing), std::sin(swing), 0.2f};
        float wa[3];
        const float l = std::sqrt(bt::Dot(wayA, wayA));
        for (int k = 0; k < 3; ++k) wa[k] = wayA[k] / l;
        const float handB[3] = {55.0f + (image == 450 ? 90.0f : 0.0f), 20.0f, 125.0f};
        const float wayB[3] = {0.0f, -0.3f, 0.95393920f};
        float fa[16], fb[16];
        MakeFrame(handA, wa, katana.hand, fa);
        MakeFrame(handB, wayB, tanto.hand, fb);
        const bool active = !(image >= 300 && image < 310);
        const float handsA = image >= 500 ? 2.0f : 1.0f;
        const float dt = image % 2 == 0 ? 1.0f / 90.0f : 0.0f;  // the second eye repeats the first
        const wc::Result r = now.Update(fa, a, handsA, fb, b, 1.0f, active, dt, bt::kTurnLength);
        const wb::Result r0 = before.Update(fa, a0, handsA, fb, b0, 1.0f, active, dt, bt::kTurnLength);
        same = same && Same(r.fix, r0.fix) && Same(r.pivot, r0.pivot) && r.touching == r0.touching &&
               static_cast<int>(r.event) == static_cast<int>(r0.event) && Same(r.speed, r0.speed) &&
               Same(r.push, r0.push) && Same(r.along, r0.along) && Same(r.at, r0.at) && Same(r.n, r0.n);
        clashed = clashed || r.event == wc::Event::Clash;
        through = through || r.event == wc::Event::Through;
        touched = touched || r.touching;
    }
    Check("golden: the pair solver: the katana x the tanto bit for bit over a bout", same);
    Check("golden: the bout met (touch), clashed and let through", touched && clashed && through);
    Check("golden: the counts", now.through() == before.through() && now.started() == before.started());
}

// --- C4: real shapes --------------------------------------------------------------------------------
void TestShapes() {
    // A round shield (bout 308: 62 cm) and a buckler: a face across its X.
    const fw::Foreign round = fw::Make(17, -31.0f, 31.0f);
    const cl::Collider r = cl::ColliderOf(round.def);
    Check("shield: made", round.ok && round.shield);
    Check("shield: its face, from its row's half width", r.Face() && r.halfWidth == round.radius &&
                                                             r.build == cl::Build::Shield &&
                                                             r.material == cl::Material::Wood);
    const wc::Shape p = cl::PairView(r);
    Check("shield: five strips side by side", p.strips == cl::kShieldStrips && p.stripX[0] < -15.0f &&
                                                  p.stripX[p.strips - 1] > 15.0f && p.stripX[p.strips / 2] == 0.0f);
    float gap = 0.0f;
    for (int k = 1; k < p.strips; ++k) gap = std::fmax(gap, p.stripX[k] - p.stripX[k - 1]);
    Check("shield: no blade passes between two strips", gap <= 2.0f * (p.radius[1] + cl::kThinnestBlade) + 1e-4f);
    Check("shield: its outer strips reach its rim", std::fabs(p.stripX[0]) + p.radius[0] <= round.radius + 1e-3f &&
                                                       std::fabs(p.stripX[0]) + p.radius[0] >= round.radius - 1e-3f);
    Check("shield: thinner than a ball its size", p.radius[0] < 0.25f * round.radius);
    const bt::Shape t = cl::TouchView(r);
    bool ordered = true;
    for (int i = 1; i < bt::kPoints; ++i) ordered = ordered && t.local[i][2] >= t.local[i - 1][2];
    Check("shield: the world's points in order along its Z", ordered);
    Check("shield: the world sees its rims across X", t.local[2][0] < -20.0f && t.local[3][0] > 20.0f);
    Check("shield: the world's hand is its middle", t.local[bt::kHand][2] == 0.0f && t.local[bt::kHand][0] == 0.0f);
    const sb::Shape b = cl::BodyView(r);
    float wide = 0.0f, lowest = 1e9f;
    for (int i = 0; i < sb::kSamples; ++i) {
        wide = std::fmax(wide, std::fabs(b.local[i][0]));
        lowest = std::fmin(lowest, b.local[i][2]);
    }
    Check("shield: room at the body, every edge", wide + b.radius[0] <= round.radius - cl::kShieldBodyRoom + 1e-3f &&
                                                     lowest - b.radius[0] >= round.def.spec.pommel + cl::kShieldBodyRoom - 1e-3f);
    Check("shield: the body sees its face across", wide > 10.0f);
    // The guard from the same collider: as ShieldGuard.h's segment, with its half width.
    float ga[3], gb[3], ra[3], rb[3], reach = 0.0f;
    Check("shield: the guard's segment from the collider",
          cl::GuardSegment(r, ga, gb, &reach) && shieldguard::Segment(round.def.spec.pommel, round.def.spec.tip, round.radius, ra, rb) &&
              Same(ga, ra) && Same(gb, rb) && reach == round.radius);
    // Without C4's shapes (no_weapon_collide.txt): today's thin line.
    const cl::Collider r0 = cl::ColliderOf(round.def, false);
    Check("shield: today's shapes without C4", !r0.Face() && cl::PairView(r0).strips == 1);
    Check("shield: a shield's recoil", cl::RecoilClass(r) == recoil::Weapon::Shield);

    // The heavies: a fat head (mace ~9 cm, axe ~6 cm).
    const fw::Foreign mace = fw::Make(33, -20.0f, 163.0f), axe = fw::Make(50, -15.0f, 95.0f);
    const cl::Collider m = cl::ColliderOf(mace.def), x = cl::ColliderOf(axe.def);
    Check("heavy: made", mace.ok && axe.ok && m.FatHead() && x.FatHead());
    Check("heavy: the mace's head 9 cm, the axe's 6", m.headRadius == 9.0f && x.headRadius == 6.0f);
    const sb::Shape mb = cl::BodyView(m);
    Check("heavy: the body sees its head fat, its haft thin",
          mb.radius[sb::kSamples - 2] == 9.0f && mb.radius[0] == cl::kHaftRadius);
    const bt::Shape mt = cl::TouchView(m);
    Check("heavy: the world sees its head fat", mt.radius[3] == 9.0f && mt.radius[bt::kTip] == 9.0f &&
                                                    mt.radius[0] == hb::Katana(0.0f).pommelRadius);
    const wc::Shape mp = cl::PairView(m);
    Check("heavy: the pair sees its head fat", mp.radius[1] == 9.0f && mp.radius[3] == 9.0f && mp.strips == 1);
    Check("heavy: a heavy's recoil, a pole's", cl::RecoilClass(m) == recoil::Weapon::Heavy &&
                                                   cl::RecoilClass(cl::ColliderOf(fw::Make(15, -115.0f, 140.0f).def)) ==
                                                       recoil::Weapon::Pole);
    Check("heavy: iron head, wooden haft", m.material == cl::Material::Iron && m.haft == cl::Material::Wood);
}

// --- Lying capsules --------------------------------------------------------------------------------
void TestLying() {
    const float frame[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 100, 50, 0, 1};
    sb::Capsule caps[5];
    // A lying saber: its blade, guard to tip, as the katana's other blade was.
    const fw::Foreign saber = fw::Make(8, -22.0f, 85.0f);
    int n = cl::LyingCapsules(cl::ColliderOf(saber.def), frame, caps, 5);
    Check("lying: a sword is one capsule, guard to tip", n == 1 && caps[0].a[2] == saber.def.spec.guard &&
                                                             caps[0].b[2] == saber.def.spec.tip &&
                                                             caps[0].radius == saber.def.spec.bladeRadius &&
                                                             caps[0].a[0] == 100.0f && caps[0].a[1] == 50.0f);
    // The katana: as LyingKatanaCollider had it (its guard 9 to its tip 85, 1.2 cm).
    n = cl::LyingCapsules(cl::ColliderOf(hb::Katana(0.0f), "the katana"), frame, caps, 5);
    Check("lying: the katana as before", n == 1 && caps[0].a[2] == bt::kAlong[2] && caps[0].b[2] == bt::kAlong[bt::kTip] &&
                                             caps[0].radius == bt::kRadius[3]);
    // A spear: its haft and its head.
    const fw::Foreign spear = fw::Make(15, -115.0f, 140.0f);
    n = cl::LyingCapsules(cl::ColliderOf(spear.def), frame, caps, 5);
    Check("lying: a pole is its haft and its head", n == 2 && caps[0].radius == cl::kHaftRadius &&
                                                        caps[0].a[2] == spear.def.spec.pommel &&
                                                        caps[1].b[2] == spear.def.spec.tip);
    // A round shield: three strips.
    n = cl::LyingCapsules(cl::ColliderOf(fw::Make(17, -31.0f, 31.0f).def), frame, caps, 5);
    Check("lying: a shield is three strips across", n == 3 && caps[0].a[0] < 100.0f && caps[2].a[0] > 100.0f);
    Check("lying: never more than asked", cl::LyingCapsules(cl::ColliderOf(spear.def), frame, caps, 1) == 1);
}

// --- At a clash ------------------------------------------------------------------------------------
void TestClash() {
    const cl::Collider katana = cl::ColliderOf(hb::Katana(0.0f), "the katana");
    const cl::Collider tanto = cl::ColliderOf(weapon::TantoDef(-4.7f, 36.1f, 2.5f, 0.35f));
    const cl::Collider spear = cl::ColliderOf(fw::Make(15, -115.0f, 140.0f).def);
    const cl::Collider shield = cl::ColliderOf(fw::Make(17, -31.0f, 31.0f).def);
    Check("clash: the katana x the tanto: steel on steel, as before (SolidMetal)",
          cl::SparkSurface(katana, 2, tanto, 1) == 3 && cl::SparkSurface(katana, 0, tanto, 0) == 3 &&
              cl::SparkSurface(katana, -1, tanto, -1) == 3);
    Check("clash: on a spear's haft: wood", cl::SparkSurface(katana, 2, spear, 0) == 7);
    Check("clash: on a spear's head: steel", cl::SparkSurface(katana, 2, spear, 2) == 3);
    Check("clash: on a shield: wood", cl::SparkSurface(katana, 3, shield, 1) == 7);
    char text[200];
    Check("describe: a line", cl::Describe(shield, text, sizeof(text)) > 10 && std::strstr(text, "shield") != nullptr);
    Check("describe: the katana", cl::Describe(katana, text, sizeof(text)) > 10 && std::strstr(text, "the katana") != nullptr);
}

// --- C3: a lying enemy weapon stops a held katana (SwordBody.h kMoreLying) ----------------------------
void TestLyingStops() {
    const hb::Spec katana = hb::Katana(0.0f);
    const cl::Collider kc = cl::ColliderOf(katana, "the katana");
    const sb::Shape shape = cl::BodyView(kc);
    // A saber lying across, 60 cm out along X, its blade along Y.
    const fw::Foreign saber = fw::Make(8, -22.0f, 85.0f);
    const float lies[16] = {1, 0, 0, 0, 0, 0, 1, 0, 0, -1, 0, 0, 60.0f, 40.0f, 100.0f, 1};
    sb::Capsule caps[sb::kMostCapsules] = {};
    const int got = cl::LyingCapsules(cl::ColliderOf(saber.def), lies, &caps[sb::kMoreLying], sb::kMoreLyingCount);
    sb::Stopper stopper;
    bool met = false;
    float deepest = 0.0f;
    for (int image = 0; image < 90; ++image) {
        // The katana held level along X at the saber's height, swept down through it from above.
        const float hand[3] = {0.0f, 0.0f, 112.0f - 0.3f * image}, way[3] = {1.0f, 0.0f, 0.0f};
        float sword[16];
        MakeFrame(hand, way, katana.hand, sword);
        const bt::Correction fix = stopper.Update(sword, shape, caps, sb::kMostCapsules, nullptr, 0, true,
                                                  1.0f / 90.0f, bt::kTurnLength);
        met = met || (stopper.met() & (1u << sb::kMoreLying)) != 0;
        // How far the drawn blade went below the lying blade's top.
        float pivot[3], p[3], drawn[3];
        bt::ToWorld(shape.hand, sword, pivot);
        const float at[3] = {0.0f, 0.0f, 60.0f};
        bt::ToWorld(at, sword, p);
        bt::Place(fix, pivot, p, drawn);
        deepest = std::fmax(deepest, (100.0f + caps[sb::kMoreLying].radius) - (drawn[2] - shape.radius[3]));
    }
    Check("c3: a lying saber is one capsule", got == 1);
    Check("c3: a held katana meets a lying enemy saber", met);
    Check("c3: and rests on it, not through it (within the solve's 2 cm)", deepest < 2.0f);
    Check("c3: room for four lying capsules", sb::kMoreLyingCount == 4 && sb::kMostCapsules <= 32);
}

// --- C2: any two held weapons meet (the katana x an enemy's saber, x a spear) ----------------------
void TestRegistryPair() {
    const hb::Spec katana = hb::InHand(hb::Katana(0.0f), 1, dualwield::Grip::Forward);
    const fw::Foreign saber = fw::Make(8, -22.0f, 85.0f), spear = fw::Make(15, -115.0f, 140.0f);
    const cl::Collider others[2] = {cl::ColliderOf(saber.def), cl::ColliderOf(spear.def)};
    for (int o = 0; o < 2; ++o) {
        const wc::Shape a = cl::PairView(cl::ColliderOf(katana, "the katana"));
        const wc::Shape b = cl::PairView(others[o]);
        wc::Pair pair;
        bool touched = false, apart = true;
        for (int image = 0; image < 120; ++image) {
            // The other held across, still; the katana, below it, pushed up into it.
            const float handB[3] = {60.0f, 0.0f, 120.0f}, wayB[3] = {0.0f, 1.0f, 0.0f};
            const float handA[3] = {30.0f, 0.0f, 100.0f + 0.25f * image}, wayA[3] = {1.0f, 0.0f, 0.0f};
            float fa[16], fb[16];
            MakeFrame(handA, wayA, katana.hand, fa);
            MakeFrame(handB, wayB, others[o].spec.hand, fb);
            const wc::Result r = pair.Update(fa, a, 1.0f, fb, b, 1.0f, true, 1.0f / 90.0f, bt::kTurnLength);
            touched = touched || r.touching;
            if (r.touching) {
                // Held apart: the katana's drawn blade stays on its own side of the other's.
                apart = apart && r.push > 0.0f && r.pieceA >= 1 && r.pieceB >= 0;
            }
        }
        Check(o == 0 ? "c2: the katana x an enemy's saber meet" : "c2: the katana x an enemy's spear meet", touched && apart);
    }
    Check("c2: a pole's recoil, a sword's", cl::RecoilClass(others[1]) == recoil::Weapon::Pole &&
                                               cl::RecoilClass(others[0]) == recoil::Weapon::Sword);
}

}  // namespace

// 2026-12-15/16: a shield in its solved hold (ForeignWeapon.h HoldShield: its long axis along the
// controller's handle, its outer face ahead): its face and guard are in its own frame, so the stop
// and the guard turn with what is drawn. Built from the held frame of each hand, the face's strips
// run along that frame's Z and lie across its X; the guard's segment along its Z. With the
// controller upright (a raised fist), the strips and the guard stand up and the face spreads
// across, ahead of the fist.
void TestShieldRollFollows() {
    fw::Foreign made = fw::Make(18, -41.0f, 42.0f);
    fw::Foreign f = made;
    fw::HoldShield(f, fw::kShieldRoll, fw::kShieldRoll, fw::kShieldPitch, fw::kShieldPitch);  // the solved hold
    const cl::Collider c = cl::ColliderOf(made.def), cr = cl::ColliderOf(f.def);
    Check("shield roll: the same collider (its own frame)", c.Face() && cr.Face() && c.halfWidth == cr.halfWidth &&
                                                                 c.spec.pommel == cr.spec.pommel && c.spec.tip == cr.spec.tip);
    const float hand[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    for (int side = 0; side < 2; ++side) {
        fw::Foreign held = f;
        fw::ForSide(held, side);
        float plain[16], frame[16];
        const bool ok = weapon::FrameFromHand(made.def, side, weapon::Grip::Forward, 0.0f, hand, plain) &&
                        weapon::FrameFromHand(held.def, side, weapon::Grip::Forward, 0.0f, hand, frame);
        Check("shield roll: framed in each hand", ok);
        float zTurn = 0.0f;
        for (int k = 0; k < 3; ++k) zTurn += plain[8 + k] * frame[8 + k];
        Check("shield roll: the frame turned (its long axis moved)", std::fabs(zTurn) < 0.99f);
        sb::Capsule caps[4];
        const int n = cl::LyingCapsules(cr, frame, caps, 4);
        Check("shield roll: three strips from the rolled frame", n == 3);
        bool along = true, across = true;
        for (int i = 0; i < n; ++i) {
            float d[3], len = 0.0f, dz = 0.0f;
            for (int k = 0; k < 3; ++k) {
                d[k] = caps[i].b[k] - caps[i].a[k];
                len += d[k] * d[k];
            }
            len = std::sqrt(len);
            for (int k = 0; k < 3; ++k) dz += d[k] / len * frame[8 + k];
            along = along && dz > 0.999f;
        }
        // The outer strips apart along the rolled X, none along its Y (the face's thin axis).
        float apart[3], ax = 0.0f, ay = 0.0f;
        for (int k = 0; k < 3; ++k) apart[k] = caps[2].a[k] - caps[0].a[k];
        for (int k = 0; k < 3; ++k) {
            ax += apart[k] * frame[k];
            ay += apart[k] * frame[4 + k];
        }
        across = ax > 20.0f && std::fabs(ay) < 1e-3f;
        Check("shield roll: the face's strips along the rolled Z", along);
        Check("shield roll: the face across the rolled X", across);
        float ga[3], gb[3], reach = 0.0f, wa[3], wb[3];
        Check("shield roll: the guard's segment", cl::GuardSegment(cr, ga, gb, &reach) && reach == fw::kTallGuardWide);
        bt::ToWorld(ga, frame, wa);
        bt::ToWorld(gb, frame, wb);
        float g[3], gl = 0.0f, gz = 0.0f;
        for (int k = 0; k < 3; ++k) {
            g[k] = wb[k] - wa[k];
            gl += g[k] * g[k];
        }
        gl = std::sqrt(gl);
        for (int k = 0; k < 3; ++k) gz += g[k] / gl * frame[k];
        Check("shield roll: the tall guard along the rolled X, its 126 cm", gz > 0.999f && std::fabs(gl + 2.0f * reach - 126.0f) < 1e-2f);
        // A raised fist: the fingers level ahead, the thumb up.
        nativearms::HandTarget t{};
        const float ahead[3] = {0.0f, 0.0f, -1.0f}, up[3] = {0.0f, 1.0f, 0.0f};
        for (int k = 0; k < 3; ++k) {
            t.wrist[k] = 0.0f;
            t.fingers[k] = ahead[k];
            t.thumb[k] = up[k];
        }
        float joint[16], raised[16];
        Check("shield hold: framed from a raised fist", dualwield::HandJoint(side, t, joint) &&
                                                            weapon::FrameFromHand(held.def, side, weapon::Grip::Forward,
                                                                                  0.0f, joint, raised));
        sb::Capsule up3[4];
        const int m = cl::LyingCapsules(cr, raised, up3, 4);
        float stand = 1.0f, spread[3], depth = 0.0f, wide = 0.0f;
        for (int i = 0; i < m; ++i) {
            float dv[3], len = 0.0f;
            for (int k = 0; k < 3; ++k) {
                dv[k] = up3[i].b[k] - up3[i].a[k];
                len += dv[k] * dv[k];
            }
            stand = std::fmin(stand, std::fabs(dv[1]) / std::sqrt(len));
        }
        for (int k = 0; k < 3; ++k) spread[k] = up3[m - 1].a[k] - up3[0].a[k];
        depth = std::fabs(spread[2]);
        wide = std::fabs(spread[0]);
        Check("shield hold: a raised fist's face strips stand up", m == 3 && stand > 0.999f);
        Check("shield hold: a raised fist's face spreads across, not ahead", wide > 20.0f && depth < 1e-2f);
        float ra[3], rb[3], wa2[3], wb2[3], rr = 0.0f;
        cl::GuardSegment(cr, ra, rb, &rr);
        bt::ToWorld(ra, raised, wa2);
        bt::ToWorld(rb, raised, wb2);
        float gv[3], gn = 0.0f;
        for (int k = 0; k < 3; ++k) {
            gv[k] = wb2[k] - wa2[k];
            gn += gv[k] * gv[k];
        }
        Check("shield hold: the tall guard across the raised Z", std::fabs(gv[1]) / std::sqrt(gn) < 0.001f);
    }
}

// 2026-12-16: the round shield spun round its face (ForeignWeapon.h HoldShield shield_spin, for its
// cutout): the face's strips and the guard follow the spun frame, so the stop matches what is drawn.
void TestShieldSpinFollows() {
    const fw::Foreign made = fw::Make(17, -34.0f, 34.0f);
    fw::Foreign f = made;
    fw::HoldShield(f, fw::kShieldRoll, fw::kShieldRoll, fw::kShieldPitch, fw::kShieldPitch, fw::kShieldSpin,
                   enemyweapons::MirroredSpin(fw::kShieldSpin));
    const cl::Collider c = cl::ColliderOf(f.def);
    for (int side = 0; side < 2; ++side) {
        fw::Foreign held = f;
        fw::ForSide(held, side);
        nativearms::HandTarget t{};
        const float ahead[3] = {0.0f, 0.0f, -1.0f}, up[3] = {0.0f, 1.0f, 0.0f};
        for (int k = 0; k < 3; ++k) {
            t.wrist[k] = 0.0f;
            t.fingers[k] = ahead[k];
            t.thumb[k] = up[k];
        }
        float joint[16], frame[16];
        Check("shield spin: framed from a raised fist",
              dualwield::HandJoint(side, t, joint) &&
                  weapon::FrameFromHand(held.def, side, weapon::Grip::Forward, 0.0f, joint, frame));
        Check("shield spin: its cutout (-X) at the top", -frame[1] > 0.999f);
        sb::Capsule caps[4];
        const int n = cl::LyingCapsules(c, frame, caps, 4);
        bool along = n == 3;
        for (int i = 0; i < n; ++i) {
            float d[3], len = 0.0f, dz = 0.0f;
            for (int k = 0; k < 3; ++k) {
                d[k] = caps[i].b[k] - caps[i].a[k];
                len += d[k] * d[k];
            }
            for (int k = 0; k < 3; ++k) dz += d[k] / std::sqrt(len) * frame[8 + k];
            along = along && dz > 0.999f && std::fabs(d[1]) < 1e-3f;  // spun: its Z lies across, level
        }
        Check("shield spin: the face's strips along the spun Z", along);
        float ga[3], gb[3], r = 0.0f, wa[3], wb[3];
        cl::GuardSegment(c, ga, gb, &r);
        bt::ToWorld(ga, frame, wa);
        bt::ToWorld(gb, frame, wb);
        Check("shield spin: the guard along the spun Z, level", std::fabs(wb[1] - wa[1]) < 1e-3f && r == made.radius);
    }
}

// The tall shield with the owner's trims (2026-12-17): the right hand is the left's exact mirror, its
// rings (+X) up while the forearm is across and the back of the hand up, and its guard upright.
void TestTallShieldMirror() {
    const enemyweapons::Switch sw =
        enemyweapons::ParseSwitch(true, "take\nshield_pitch 90\nshield_face 180\nshield_long 15\n");
    fw::Foreign f = fw::Make(18, -41.0f, 42.0f);
    fw::HoldShield(f, sw.shieldRoll, sw.shieldRollLeft, sw.shieldPitch, sw.shieldPitchLeft, sw.shieldSpin,
                   sw.shieldSpinLeft, sw.shieldFace + sw.tallFace, sw.shieldFaceLeft + sw.tallFaceLeft,
                   sw.LongFor(sw.shieldLong, sw.tallFace), sw.LongFor(sw.shieldLongLeft, sw.tallFaceLeft));
    float frames[2][16] = {};
    for (int side = 0; side < 2; ++side) {
        fw::Foreign held = f;
        fw::ForSide(held, side);
        nativearms::HandTarget t{};
        const float fingers[3] = {0.0f, 0.0f, -1.0f}, thumb[3] = {side == 0 ? 1.0f : -1.0f, 0.0f, 0.0f};
        for (int k = 0; k < 3; ++k) {
            t.wrist[k] = 0.0f;
            t.fingers[k] = fingers[k];
            t.thumb[k] = thumb[k];
        }
        float joint[16];
        Check("tall shield: framed", dualwield::HandJoint(side, t, joint) &&
                                         weapon::FrameFromHand(held.def, side, weapon::Grip::Forward, 0.0f, joint, frames[side]));
        Check("tall shield: its rings up in each hand", frames[side][1] > 0.9f);
    }
    bool mirror = true;
    for (int row = 0; row < 2; ++row) {  // X and Y (the face): left and right exchanged
        for (int k = 0; k < 3; ++k) {
            mirror = mirror && std::fabs(frames[0][row * 4 + k] - (k == 0 ? -1.0f : 1.0f) * frames[1][row * 4 + k]) < 1e-3f;
        }
    }
    Check("tall shield: the right hand the left's mirror", mirror);
}

int main() {
    TestTallShieldMirror();
    TestGoldenKatana();
    TestGoldenTanto();
    TestGoldenEnemy();
    TestPairBitForBit();
    TestLying();
    TestClash();
    TestRegistryPair();
    TestShapes();
    TestLyingStops();
    TestShieldRollFollows();
    TestShieldSpinFollows();
    std::printf("collision_layer_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
