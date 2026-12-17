// Offline checks for the back slot (src/game/BackSlot.h) and the gadget belt that made room for it
// (TorsoGadgets.h kPlaces, ClaimBelt), and the slot's line in the equipment record (Equipment.h).
//
//   build\bin\backslot_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "game/BackSlot.h"
#include "game/BeltSurface.h"
#include "game/SwordBody.h"
#include "game/Equipment.h"
#include "game/ForeignWeapon.h"
#include "game/TorsoGadgets.h"

namespace bs = tsv::backslot;
namespace tg = tsv::torsogadgets;
namespace eq = tsv::equipment;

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

// MissWhy's reason, "" when it slings (null). 2026-12-15: the test built a std::string straight
// from it; with the reach raised to 32 the "out of the zone" case at 30 cm slung, MissWhy gave
// null, and std::string(nullptr) read address 0 (the segfault).
std::string Why(const char* why) { return why ? std::string(why) : std::string(); }

bool Near(float a, float b, float tolerance) { return std::fabs(a - b) <= tolerance; }

float Dist(const float a[3], const float b[3]) {
    return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}

// Jin standing, his axes the model's: the chest 129 up, the hips 98; the left arm held out in
// front, palm down.
tg::Body Standing() {
    tg::Body b;
    b.chest[0] = 6.0f;
    b.chest[2] = 129.0f;
    b.hips[0] = 7.0f;
    b.hips[2] = 98.0f;
    b.wristKnown = true;
    b.wrist[0] = 50.0f;
    b.wrist[1] = 15.0f;
    b.wrist[2] = 120.0f;
    b.elbowKnown = true;
    b.elbow[0] = 24.0f;
    b.elbow[1] = 18.0f;
    b.elbow[2] = 118.0f;
    b.wristUpKnown = true;
    b.wristUp[2] = 1.0f;
    return b;
}

void ChestPoint(const tg::Body& b, float f, float l, float u, float out[3]) {
    const float o[3] = {f, l, u};
    tg::AnchorPoint(b, tg::Anchor::Chest, o, out);
}

void TestConfig() {
    const bs::Config d = bs::Parse("");
    Check("config: on with nothing", d.on && Near(d.reach, 32.0f, 0.01f) && Near(d.slow, 450.0f, 0.01f));
    Check("config: off", !bs::Parse("off\n").on);
    const bs::Config c = bs::Parse("reach 30\nslow 500\n");
    Check("config: numbers", c.on && Near(c.reach, 30.0f, 0.01f) && Near(c.slow, 500.0f, 0.01f));
    const bs::Config k = bs::Parse("reach 1 slow 99999");
    Check("config: kept in range", Near(k.reach, 8.0f, 0.01f) && Near(k.slow, 1000.0f, 0.01f));
    Check("config: a bad number skipped", bs::Parse("reach x off").on == false);
}

void TestZone() {
    const tg::Body b = Standing();
    const bs::Config c;
    float at[3];
    ChestPoint(b, bs::kSpot[0], bs::kSpot[1], bs::kSpot[2], at);
    Check("zone: the spot itself", Near(bs::ZoneDistance(b, at), 0.0f, 0.01f) && bs::InZone(c, 0.0f));
    ChestPoint(b, -12.0f, -15.0f, 45.0f, at);
    Check("zone: 17 cm over it is in", bs::InZone(c, bs::ZoneDistance(b, at)));
    ChestPoint(b, 10.0f, -15.0f, 28.0f, at);
    Check("zone: in front of the shoulder is not", bs::ZoneDistance(b, at) < 0.0f);
    ChestPoint(b, -12.0f, 16.0f, 28.0f, at);
    Check("zone: behind the left shoulder (the bow) is not", !bs::InZone(c, bs::ZoneDistance(b, at)));
    // The bow's spot (BowGrips.h kBowSpot, Chest {-5, 15, 48} at 13:20 of 2026-12-16, {-16, 15,
    // 47} since fix/bow-visible-spot: the bow's grip as it sits) is well clear, both.
    ChestPoint(b, -5.0f, 15.0f, 48.0f, at);
    Check("zone: the bow's spot is out of it", !bs::InZone(c, bs::ZoneDistance(b, at)));
    ChestPoint(b, -16.0f, 15.0f, 47.0f, at);
    Check("zone: the bow's grip as it sits is out of it", !bs::InZone(c, bs::ZoneDistance(b, at)));
    Check("zone: nothing known", bs::ZoneDistance(b, nullptr) < 0.0f);
    // At the widest reach (40) the left side of the back is still not the zone (kRightOf).
    const bs::Config wide = bs::Parse("reach 40");
    ChestPoint(b, -12.0f, 5.0f, 28.0f, at);
    Check("zone: left of the spine is not, at any reach", bs::ZoneDistance(b, at) < 0.0f);
    ChestPoint(b, -5.0f, 15.0f, 48.0f, at);
    Check("zone: the bow's spot is out of the widest one", !bs::InZone(wide, bs::ZoneDistance(b, at)));
    ChestPoint(b, -12.0f, 0.0f, 28.0f, at);
    Check("zone: on the spine, 15 cm left of the spot, is in", bs::InZone(c, bs::ZoneDistance(b, at)));
    ChestPoint(b, -12.0f, -15.0f, 28.0f + 30.0f, at);
    Check("zone: 30 cm over the spot is in at 32", bs::InZone(c, bs::ZoneDistance(b, at)));
    bs::Config off;
    off.on = false;
    Check("zone: off is never in", !bs::InZone(off, 0.0f));
}

void TestLetGo() {
    const bs::Config c;
    Check("let go: slow in the zone slings", bs::OnLetGo(c, true, 10.0f, 50.0f) == bs::LetGo::Sling);
    Check("let go: speed unknown slings", bs::OnLetGo(c, true, 10.0f, NAN) == bs::LetGo::Sling);
    Check("let go: a throw drops", bs::OnLetGo(c, true, 10.0f, c.slow + 50.0f) == bs::LetGo::Drop);
    Check("let go: out of the zone drops", bs::OnLetGo(c, true, c.reach + 5.0f, 10.0f) == bs::LetGo::Drop);
    Check("let go: not the grip (the katana came, death) drops", bs::OnLetGo(c, false, 5.0f, 10.0f) == bs::LetGo::Drop);
    Check("let go: unknown place drops", bs::OnLetGo(c, true, -1.0f, 10.0f) == bs::LetGo::Drop);
    Check("unsling: all four", bs::MayUnsling(c, true, true, true, 10.0f));
    Check("unsling: empty slot", !bs::MayUnsling(c, false, true, true, 10.0f));
    Check("unsling: hand not free", !bs::MayUnsling(c, true, false, true, 10.0f));
    Check("unsling: no press", !bs::MayUnsling(c, true, true, false, 10.0f));
    Check("unsling: far", !bs::MayUnsling(c, true, true, true, c.reach + 5.0f));
    Check("slot: one at a time, a full one swaps",
          bs::SlingInto(false, false) == bs::Into::Put && bs::SlingInto(false, true) == bs::Into::Put);
    Check("sling into a full slot, the hand open: the old one falls, never into the hand",
          bs::SlingInto(true, false) == bs::Into::SwapFalls);
    Check("sling into a full slot, the hand gripping: the old one into it",
          bs::SlingInto(true, true) == bs::Into::SwapToHand);
    // The two slots: a shield's and the rest's, and which one a press takes from.
    Check("slots: a shield has its own",
          bs::SlotOf(true) == bs::Slot::Shield && bs::SlotOf(false) == bs::Slot::Back);
    bs::Slot from = bs::Slot::Back;
    Check("take: nothing in either", !bs::TakeFrom(0, false, false, &from) && !bs::TakeFrom(1, false, false, &from));
    Check("take: both full: the right hand the back's", bs::TakeFrom(1, true, true, &from) && from == bs::Slot::Back);
    Check("take: both full: the left hand the shield", bs::TakeFrom(0, true, true, &from) && from == bs::Slot::Shield);
    Check("take: one full: either hand that one",
          bs::TakeFrom(0, true, false, &from) && from == bs::Slot::Back && bs::TakeFrom(1, false, true, &from) &&
              from == bs::Slot::Shield);
}

bool Rigid(const float m[16]) {
    for (int r = 0; r < 3; ++r) {
        const float* a = m + 4 * r;
        if (!Near(a[0] * a[0] + a[1] * a[1] + a[2] * a[2], 1.0f, 1e-3f)) return false;
        for (int q = r + 1; q < 3; ++q) {
            const float* b = m + 4 * q;
            if (!Near(a[0] * b[0] + a[1] * b[1] + a[2] * b[2], 0.0f, 1e-3f)) return false;
        }
    }
    // right handed: X x Y = Z
    const float z[3] = {m[1] * m[6] - m[2] * m[5], m[2] * m[4] - m[0] * m[6], m[0] * m[5] - m[1] * m[4]};
    return Near(z[0], m[8], 1e-3f) && Near(z[1], m[9], 1e-3f) && Near(z[2], m[10], 1e-3f);
}

void PointAt(const float m[16], float z, float out[3]) {
    for (int i = 0; i < 3; ++i) out[i] = m[12 + i] + z * m[8 + i];
}

void TestHang() {
    using tsv::foreignweapon::Make;
    Check("hang: kinds", bs::HangOf(true, false, false) == bs::Hang::Diagonal &&
                             bs::HangOf(true, true, false) == bs::Hang::HeadUp &&
                             bs::HangOf(false, false, false) == bs::Hang::HiltUp &&
                             bs::HangOf(false, false, true) == bs::Hang::Shield);
    const tg::Body b = Standing();
    const float eye[3] = {15.0f, 0.0f, 169.0f};  // TorsoGadgets.h: the view's anchor at rest
    // A spear (type 15, 265 cm): across the back, the head up over the right shoulder, the butt
    // off the floor, clear of the eyes.
    const auto spear = Make(15, -5.0f, 260.0f);
    Check("hang: a spear is made", spear.ok && spear.pole);
    float m[16], top[3], bottom[3], mid[3];
    Check("hang: the spear's frame",
          bs::SlungFrame(b, bs::Hang::Diagonal, spear.def.spec.pommel, spear.def.spec.tip, spear.def.spec.hand, m) &&
              Rigid(m));
    PointAt(m, spear.def.spec.tip, top);
    PointAt(m, spear.def.spec.pommel, bottom);
    PointAt(m, 0.5f * (spear.def.spec.pommel + spear.def.spec.tip), mid);
    Check("hang: the spear's head up and to the right", top[2] > 200.0f && top[1] < -50.0f);
    Check("hang: the spear's butt off the floor", bottom[2] > 0.0f);
    Check("hang: the spear behind him", mid[0] < b.chest[0] - 10.0f);
    // Its nearest point to the eye: not in the head's view.
    float nearest = 1e9f;
    for (float z = spear.def.spec.pommel; z <= spear.def.spec.tip; z += 1.0f) {
        float p[3];
        PointAt(m, z, p);
        nearest = std::fmin(nearest, Dist(p, eye));
    }
    Check("hang: the spear 25 cm or more from the eye", nearest >= 25.0f);
    // A sword (type 7): its hilt behind the right shoulder, the blade down to the left.
    const auto sword = Make(7, -20.0f, 95.0f);
    Check("hang: a sword's frame",
          sword.ok &&
              bs::SlungFrame(b, bs::Hang::HiltUp, sword.def.spec.pommel, sword.def.spec.tip, sword.def.spec.hand, m) &&
              Rigid(m));
    float hand[3], tip[3], pommel[3];
    PointAt(m, sword.def.spec.hand, hand);
    PointAt(m, sword.def.spec.tip, tip);
    PointAt(m, sword.def.spec.pommel, pommel);
    Check("hang: the sword's hilt up, tip down to the left", hand[2] > tip[2] + 60.0f && tip[1] > hand[1]);
    Check("hang: the sword's hand place is the way's", Near(hand[0], b.chest[0] + bs::kHiltUp.at[0], 0.01f) &&
                                                          Near(hand[2], b.chest[2] + bs::kHiltUp.at[2], 0.01f));
    Check("hang: the sword's pommel clear of the eye", Dist(pommel, eye) >= 25.0f);
    // A mace (type 33, 183 cm): head up, its foot off the floor.
    const auto mace = Make(33, -10.0f, 173.0f);
    Check("hang: a mace's frame",
          mace.ok && mace.heavy &&
              bs::SlungFrame(b, bs::Hang::HeadUp, mace.def.spec.pommel, mace.def.spec.tip, mace.def.spec.hand, m) &&
              Rigid(m));
    PointAt(m, mace.def.spec.tip, top);
    PointAt(m, mace.def.spec.pommel, bottom);
    Check("hang: the mace's head up, its foot off the floor", top[2] > bottom[2] + 150.0f && bottom[2] > 0.0f);
    Check("hang: a bad length", !bs::SlungFrame(b, bs::Hang::HiltUp, 10.0f, 5.0f, 0.0f, m));
    Check("hang: a shield has its own way", !bs::SlungFrame(b, bs::Hang::Shield, -31.0f, 31.0f, 0.0f, m));
}

// The stowed shield (2026-12-17): flat across the back, its outer face (-Y) out, upright, clear of a
// modeled body (bow_place_selftest's, cm from the chest joint), and a weapon over it.
float BoxRoom(const float p[3], const float lo[3], const float hi[3]) {
    float d2 = 0.0f;
    for (int k = 0; k < 3; ++k) {
        const float v = p[k] < lo[k] ? lo[k] - p[k] : p[k] > hi[k] ? p[k] - hi[k] : 0.0f;
        d2 += v * v;
    }
    return std::sqrt(d2);
}

void TestShieldOnBack() {
    using tsv::foreignweapon::Make;
    const tg::Body b = Standing();
    const bs::Config c;
    const float eye[3] = {15.0f, 0.0f, 169.0f};
    struct Case {
        const char* name;
        int32_t type;
        float saddle;
    };
    for (const Case& k : {Case{"the tall one", 18, 0.0f}, Case{"the tall one in the saddle", 18, 1.0f},
                          Case{"the round one", 17, 0.0f}, Case{"the round one in the saddle", 17, 1.0f}}) {
        bs::ShieldPlane p;
        float m[16];
        char name[160];
        const auto check = [&](const char* what, bool ok) {
            std::snprintf(name, sizeof(name), "shield, %s: %s", k.name, what);
            Check(name, ok);
        };
        check("a place", bs::PlaneOf(b, c, k.type, k.saddle, &p));
        bs::ShieldFrame(p, m);
        check("its frame", Rigid(m));
        check("its outer face out, away from the back", -m[4] < -0.95f);
        check("upright (the rings up, or the cutout)", (k.type == 18 ? m[2] : -m[2]) > 0.95f);
        // Its shape in its own frame, from the meshes: the ridge, the bosses and the side edges.
        const bool tall = k.type == 18;
        const float lo[3] = {b.chest[0] - 13.0f, -19.0f, b.chest[2] - 35.0f};
        const float hi[3] = {b.chest[0] + 12.0f, 19.0f, b.chest[2] + 12.0f};
        const float head[3] = {b.chest[0] + 1.0f, 0.0f, b.chest[2] + 40.0f};
        float back = 1e9f, skull = 1e9f, low = 1e9f;
        const float half = bs::ShieldShapeOf(k.type).half;
        for (float x = -half; x <= half; x += 3.0f) {
            for (float z = -1.0f; z <= 1.0f; z += 0.1f) {
                const float wide = tall ? 33.0f : std::sqrt(std::fmax(0.0f, half * half - x * x));
                const float y = tall ? -10.0f + 23.0f * z * z : -8.0f * (1.0f - (x * x / (half * half)));
                const float q[3] = {x, y, z * wide};
                float at[3];
                for (int i = 0; i < 3; ++i) at[i] = m[12 + i] + q[0] * m[i] + q[1] * m[4 + i] + q[2] * m[8 + i];
                back = std::fmin(back, BoxRoom(at, lo, hi));
                skull = std::fmin(skull, Dist(at, head) - 12.0f);
                low = std::fmin(low, at[2]);
            }
        }
        check("clear of the back by 8 cm", back >= 8.0f);
        check("clear of the head by 12 cm", skull >= 12.0f);
        if (k.saddle == 0.0f) check("off the ground", low >= bs::kOverGround - 0.5f);
        const float cm = bs::ShieldDistance(p, k.type, eye);
        std::snprintf(name, sizeof(name), "shield, %s: clear of the view at rest (%.0f cm)", k.name, cm);
        Check(name, cm >= 32.0f);
        // A sword over it: outside its outermost, its hilt still up behind the right shoulder.
        const auto sword = Make(7, -20.0f, 95.0f);
        float w[16], hand[3];
        check("a sword over it",
              bs::SlungFrame(b, bs::Hang::HiltUp, sword.def.spec.pommel, sword.def.spec.tip, sword.def.spec.hand, w,
                             &p, 1.0f) && Rigid(w));
        bool outside = true;
        for (float z = sword.def.spec.pommel; z <= sword.def.spec.tip; z += 2.0f) {
            float at[3], d = 0.0f;
            PointAt(w, z, at);
            for (int i = 0; i < 3; ++i) d += (at[i] - p.at[i]) * p.forward[i];
            outside = outside && d <= -(p.out + bs::kOverShield) + 0.5f;
        }
        check("the whole sword outside the shield", outside);
        PointAt(w, sword.def.spec.hand, hand);
        check("the hilt at the right shoulder's side and height",
              hand[1] < -8.0f && Near(hand[2], b.chest[2] + bs::kHiltUp.at[2], k.saddle > 0.0f ? 14.0f : 6.0f));
    }
    // No shield, or its share 0: the weapon where it hung before.
    float was[16], none[16];
    bs::ShieldPlane p;
    bs::PlaneOf(b, c, 18, 0.0f, &p);
    bs::SlungFrame(b, bs::Hang::HiltUp, -20.0f, 95.0f, 4.0f, was);
    bs::SlungFrame(b, bs::Hang::HiltUp, -20.0f, 95.0f, 4.0f, none, &p, 0.0f);
    Check("shield: none, the weapon on the back as before", std::memcmp(was, none, sizeof(was)) == 0);
    // Crouched: the tall one is lifted off the ground.
    tg::Body crouched = b;
    crouched.chest[2] = 95.0f;
    Check("shield: crouched, lifted off the ground",
          bs::PlaneOf(crouched, c, 18, 0.0f, &p) &&
              p.at[2] - bs::kTallShape.half * p.up[2] >= bs::kOverGround - 0.1f);
    // Its distance: 0 in it, right beside it.
    float board[3], beside[3];
    for (int i = 0; i < 3; ++i) board[i] = p.at[i] - 10.0f * p.forward[i];
    Check("shield: the distance at its board is 0", bs::ShieldDistance(p, 18, board) == 0.0f);
    for (int i = 0; i < 3; ++i) beside[i] = p.at[i] + 61.5f * p.left[i];
    Check("shield: 20 cm beside its edge", Near(bs::ShieldDistance(p, 18, beside), 20.0f, 0.1f));
    // The live words.
    const bs::Config t = bs::Parse("shield_offset -30 0 -35\nshield_lean 8\nround_shield_offset -28 1 -14\nreach 20\n"
                                   "shield_saddle_lean 400\nshield_saddle_offset 1 2");
    Check("shield: its words", Near(t.tall.offset[0], -30.0f, 1e-3f) && Near(t.tall.offset[2], -35.0f, 1e-3f) &&
                                   Near(t.tall.lean, 8.0f, 1e-3f) && Near(t.round.offset[1], 1.0f, 1e-3f) &&
                                   Near(t.reach, 20.0f, 1e-3f));
    Check("shield: a bad word leaves its default", t.tallSaddle == c.tallSaddle);
    Check("shield: no file, the defaults", bs::Parse("") == c);
    // A shield's let-go behind the left shoulder: the mirror of the zone, and only there.
    float at[3];
    ChestPoint(b, bs::kSpot[0], -bs::kSpot[1], bs::kSpot[2], at);
    Check("left zone: its spot", Near(bs::LeftZoneDistance(b, at), 0.0f, 0.01f) && bs::ZoneDistance(b, at) < 0.0f);
    ChestPoint(b, bs::kSpot[0], bs::kSpot[1], bs::kSpot[2], at);
    Check("left zone: not behind the right shoulder", bs::LeftZoneDistance(b, at) < 0.0f);
    ChestPoint(b, 12.0f, 15.0f, 28.0f, at);
    Check("left zone: not in front of the shoulder", bs::LeftZoneDistance(b, at) < 0.0f);
}

void TestBelt() {
    const tg::Body b = Standing();
    float gourd[3], smoke[3], sticky[3], quiver[3], satchel[3];
    tg::PlacePoint(b, tg::kPlaces[static_cast<int>(tg::Item::Gourd)], gourd);
    tg::PlacePoint(b, tg::kPlaces[static_cast<int>(tg::Item::Smoke)], smoke);
    tg::PlacePoint(b, tg::kPlaces[static_cast<int>(tg::Item::Sticky)], sticky);
    const float q[3] = {-17.7f, -11.1f, 13.6f};  // BowGrips.h kHipQuiver
    tg::AnchorPoint(b, tg::Anchor::Belt, q, quiver);
    const float s[3] = {-20.0f, -17.0f, -4.0f};  // CameraProbe.cpp kGearSatchel
    tg::AnchorPoint(b, tg::Anchor::Belt, s, satchel);
    Check("belt: the bombs on the belt", tg::kPlaces[static_cast<int>(tg::Item::Smoke)].anchor == tg::Anchor::Belt &&
                                             tg::kPlaces[static_cast<int>(tg::Item::Sticky)].anchor == tg::Anchor::Belt);
    Check("belt: right to left, the gourd, the smoke bomb, the sticky bomb",
          gourd[1] < smoke[1] && smoke[1] < sticky[1] && sticky[1] < 0.0f);
    Check("belt: at the gourd's height", Near(smoke[2], gourd[2], 2.0f) && Near(sticky[2], gourd[2], 2.0f));
    const tg::Config c;
    const float rg = tg::ItemReach(c, tg::Item::Gourd), rs = tg::ItemReach(c, tg::Item::Smoke),
                rk = tg::ItemReach(c, tg::Item::Sticky);
    Check("belt: the bombs' reach is their own", Near(rs, tg::kBeltBombReach, 0.01f) && Near(rk, tg::kBeltBombReach, 0.01f));
    Check("belt: a bomb's reach does not cover the next place",
          Dist(gourd, smoke) > rs && Dist(smoke, sticky) > rs + 0.0f && Dist(smoke, sticky) > rk);
    Check("belt: two bombs' reaches overlap by under 6 cm (nearest wins there)", Dist(smoke, sticky) >= rs + rk - 6.0f);
    Check("belt: 10 cm or more apart", Dist(gourd, smoke) >= 10.0f && Dist(smoke, sticky) >= 10.0f);
    Check("belt: the hip quiver's 25 cm clear of the bombs", Dist(smoke, quiver) > 25.0f && Dist(sticky, quiver) > 25.0f);
    Check("belt: the satchel clear of the bombs", Dist(smoke, satchel) > 25.0f);
    // The hilt is pressed 21 to 23 cm forward and 25 to 30 cm up of the hips (the log's "gadget
    // spot" lines, 2026-12-14): the bombs are 25 cm or more below.
    const float hiltAt[3] = {22.0f, -1.4f, 27.0f};
    float hilt[3];
    tg::AnchorPoint(b, tg::Anchor::Belt, hiltAt, hilt);
    Check("belt: the hilt clear of the bombs", Dist(hilt, sticky) > 25.0f && Dist(hilt, smoke) > 25.0f);
    // The left hip (the scabbard) far.
    const float hipAt[3] = {0.0f, 18.0f, 2.0f};  // CameraProbe.cpp kGearHip
    float hip[3];
    tg::AnchorPoint(b, tg::Anchor::Belt, hipAt, hip);
    Check("belt: the scabbard's hip clear", Dist(hip, sticky) > 20.0f);
    (void)rg;
    // ClaimBelt: a hand at the hidden smoke bomb's place takes neither neighbour.
    float distance[tg::kItems], hidden[tg::kItems];
    for (int i = 0; i < tg::kItems; ++i) distance[i] = hidden[i] = -1.0f;
    distance[static_cast<int>(tg::Item::Gourd)] = Dist(smoke, gourd) - 1.0f;
    hidden[static_cast<int>(tg::Item::Smoke)] = 1.0f;
    Check("claim: the hidden smoke bomb's place keeps the gourd off",
          tg::ClaimBelt(c, distance, hidden) == 1 && distance[static_cast<int>(tg::Item::Gourd)] < 0.0f);
    for (int i = 0; i < tg::kItems; ++i) distance[i] = hidden[i] = -1.0f;
    distance[static_cast<int>(tg::Item::Gourd)] = 3.0f;
    hidden[static_cast<int>(tg::Item::Smoke)] = 9.0f;
    Check("claim: nearer the gourd, the gourd",
          tg::ClaimBelt(c, distance, hidden) == 0 && Near(distance[static_cast<int>(tg::Item::Gourd)], 3.0f, 0.01f));
    for (int i = 0; i < tg::kItems; ++i) distance[i] = hidden[i] = -1.0f;
    distance[static_cast<int>(tg::Item::Kunai)] = 5.0f;
    hidden[static_cast<int>(tg::Item::Smoke)] = 1.0f;
    Check("claim: only the belt's", tg::ClaimBelt(c, distance, hidden) == 0);
}

// The zone at 32 (and the widest, 40) does not take the other body slots' grabs: the belt's
// gadgets, the satchel and the scabbard's hip are out of reach of it; the bow and the quiver,
// whose spheres meet it, keep the presses nearer them (Yields).
void TestNeighbours() {
    const tg::Body b = Standing();
    const bs::Config c;
    const bs::Config wide = bs::Parse("reach 40");
    Check("neighbours: the reach is 32", Near(c.reach, 32.0f, 0.01f) && Near(wide.reach, 40.0f, 0.01f));
    float spot[3];
    ChestPoint(b, bs::kSpot[0], bs::kSpot[1], bs::kSpot[2], spot);
    const tg::Config gc;
    // Each belt place and its own reach: the two spheres do not meet, even at the widest zone.
    const tg::Item belt[3] = {tg::Item::Gourd, tg::Item::Smoke, tg::Item::Sticky};
    for (const tg::Item item : belt) {
        float at[3];
        tg::PlacePoint(b, tg::kPlaces[static_cast<int>(item)], at);
        Check("neighbours: a belt gadget's reach clear of the widest zone",
              Dist(at, spot) > wide.reach + tg::ItemReach(gc, item) + 5.0f);
        Check("neighbours: a hand at a belt gadget is not in the zone", !bs::InZone(wide, bs::ZoneDistance(b, at)));
    }
    float satchel[3], hip[3];
    const float s[3] = {-20.0f, -17.0f, -4.0f};  // CameraProbe.cpp kGearSatchel (Gear.h kSatchelReach 14)
    const float h[3] = {0.0f, 18.0f, 2.0f};      // CameraProbe.cpp kGearHip (kEquipReach 15)
    tg::AnchorPoint(b, tg::Anchor::Belt, s, satchel);
    tg::AnchorPoint(b, tg::Anchor::Belt, h, hip);
    Check("neighbours: the satchel clear", Dist(satchel, spot) > wide.reach + 14.0f);
    Check("neighbours: the scabbard's hip clear", Dist(hip, spot) > wide.reach + 15.0f);
    // The hip quiver (bow_grips.txt's default) and the bow: their spheres meet the zone's.
    const tsv::bowgrips::Config bg;
    float quiver[3], bow[3];
    tsv::bowgrips::SpotPoint(b, tsv::bowgrips::kHipQuiver, quiver);
    tsv::bowgrips::SpotPoint(b, tsv::bowgrips::kBowSpot, bow);
    Check("neighbours: a hand at the hip quiver is not in the zone", !bs::InZone(wide, bs::ZoneDistance(b, quiver)));
    Check("neighbours: a hand at the bow is not in the zone", !bs::InZone(wide, bs::ZoneDistance(b, bow)));
    // Between the spot and the hip quiver, nearer the quiver: the quiver's.
    bs::Rival r[bs::kMostRivals];
    float p[3];
    for (int i = 0; i < 3; ++i) p[i] = spot[i] + 0.6f * (quiver[i] - spot[i]);
    float cm = bs::ZoneDistance(b, p);
    int n = bs::Rivals(b, p, tsv::bowgrips::Quiver::Hip, bg.bowReach, bg.quiverReach, r);
    const bs::Rival* y = bs::Yields(cm, r, n);
    Check("neighbours: nearer the hip quiver, in both reaches: the quiver's",
          bs::InZone(c, cm) && y && std::string(y->name) == "quiver");
    // Nearer the spot: the slot's.
    for (int i = 0; i < 3; ++i) p[i] = spot[i] + 0.3f * (quiver[i] - spot[i]);
    cm = bs::ZoneDistance(b, p);
    n = bs::Rivals(b, p, tsv::bowgrips::Quiver::Hip, bg.bowReach, bg.quiverReach, r);
    Check("neighbours: nearer the spot: the slot's", bs::InZone(c, cm) && !bs::Yields(cm, r, n));
    // The shoulder quiver, 14 cm from the spot: a hand at it is the quiver's, one at the spot the slot's.
    float sq[3];
    tsv::bowgrips::SpotPoint(b, tsv::bowgrips::kShoulderQuiver, sq);
    cm = bs::ZoneDistance(b, sq);
    n = bs::Rivals(b, sq, tsv::bowgrips::Quiver::Shoulder, bg.bowReach, bg.quiverReach, r);
    y = bs::Yields(cm, r, n);
    Check("neighbours: at the shoulder quiver: the quiver's", bs::InZone(c, cm) && y && std::string(y->name) == "quiver");
    n = bs::Rivals(b, spot, tsv::bowgrips::Quiver::Shoulder, bg.bowReach, bg.quiverReach, r);
    Check("neighbours: at the spot with the shoulder quiver: the slot's", !bs::Yields(0.0f, r, n));
    // On the spine at the spot's height, the bow 31 cm off (within its 45): the nearer wins.
    ChestPoint(b, -8.0f, 1.0f, 24.0f, p);
    cm = bs::ZoneDistance(b, p);
    n = bs::Rivals(b, p, tsv::bowgrips::Quiver::Hip, bg.bowReach, bg.quiverReach, r);
    y = bs::Yields(cm, r, n);
    Check("neighbours: on the spine, the nearer of the bow and the slot",
          bs::InZone(c, cm) && ((y && std::string(y->name) == "bow") == (Dist(p, bow) < cm)));
    // Out of a rival's reach it never takes the press, however near; no rivals, none.
    bs::Rival far;
    far.name = "far";
    far.cm = 5.0f;
    far.reach = 4.0f;
    Check("neighbours: out of its own reach, not a rival", !bs::Yields(10.0f, &far, 1));
    Check("neighbours: none", !bs::Yields(10.0f, nullptr, 0) && bs::Rivals(b, nullptr, tsv::bowgrips::Quiver::Hip,
                                                                         45.0f, 30.0f, r) == 0);
    n = bs::Rivals(b, spot, tsv::bowgrips::Quiver::None, bg.bowReach, bg.quiverReach, r);
    Check("neighbours: no quiver, only the bow", n == 1 && std::string(r[0].name) == "bow");
}

void TestRecord() {
    eq::Snapshot s;
    s.slung[0].type = 15;
    s.slung[0].kind = bs::EquipKind(true, false, false);
    s.slung[0].mount = eq::kBack;
    const eq::Record r = eq::Build(s, {}, 5);
    const eq::Instance* i = eq::FindItem(r, "enemy_spear");
    Check("record: the slung spear", i && i->place == eq::Place::Mounted && i->mount == eq::kBack && i->tag == 15 &&
                                         i->source == "enemy");
    Check("record: its kinds are known", eq::FindKind("enemy_heavy") && eq::FindKind("enemy_shield") &&
                                             (eq::FindKind("enemy_sword")->mounts & eq::kBack));
    // The text round trip, then the load's plan: dropped, logged, not carried.
    eq::Record back;
    std::string why;
    const std::string text = eq::Write(r);
    Check("record: the text reads back", eq::Read(text, &back, &why));
    const eq::Plan p = eq::PlanApply(&back, eq::Why::Record);
    bool noted = false;
    for (const std::string& n : p.notes) noted = noted || n.find("DROPPED") != std::string::npos;
    Check("record: on a load the slung one is dropped and logged",
          p.slungLost.size() == 1 && p.carried.empty() && noted && !bs::CanRemake(15));
    eq::Snapshot shield;
    shield.slung[1].type = 17;
    shield.slung[1].kind = bs::EquipKind(false, false, true);
    shield.slung[1].mount = eq::kBack;
    const eq::Record rs = eq::Build(shield, {}, 5);
    const eq::Instance* si = eq::FindItem(rs, "enemy_shield");
    Check("record: a stowed shield on the back", si && si->mount == eq::kBack);
    // One stowed on the left forearm by an older build: read as the shield on the back.
    eq::Record old = rs;
    for (eq::Instance& o : old.items) {
        if (o.kind == "enemy_shield") o.mount = eq::kWristLeft;
    }
    eq::Record readOld;
    Check("record: an old one's text has the forearm", eq::Write(old).find("wrist_left") != std::string::npos);
    Check("record: an old one reads", eq::Read(eq::Write(old), &readOld, &why));
    const eq::Instance* oi = eq::FindItem(readOld, "enemy_shield");
    Check("record: the old forearm shield is on the back", oi && oi->mount == eq::kBack && oi->tag == 17 &&
                                                               eq::PlanApply(&readOld, eq::Why::Record).slungLost.size() == 1);
    // Both slots at once, each its own item (2026-12-17); a record with one (an old build's) reads
    // as before (above: the same text).
    eq::Snapshot both = shield;
    both.slung[0] = s.slung[0];
    const eq::Record rb = eq::Build(both, {}, 5);
    eq::Record readBoth;
    Check("record: both slots' written and read", eq::Read(eq::Write(rb), &readBoth, &why));
    const eq::Instance* bi = eq::FindItem(readBoth, "enemy_spear");
    const eq::Instance* fi = eq::FindItem(readBoth, "enemy_shield");
    Check("record: both slots' there", bi && fi && bi->mount == eq::kBack && bi->tag == 15 &&
                                           fi->mount == eq::kBack && fi->tag == 17 && bi->id != fi->id);
    Check("record: both lost on a load, each noted", eq::PlanApply(&readBoth, eq::Why::Record).slungLost.size() == 2);
    eq::Snapshot none;
    const eq::Record rn = eq::Build(none, {}, 5);
    Check("record: none slung, none written", !eq::FindItem(rn, "enemy_spear") && !eq::FindItem(rn, "enemy_shield"));
}

// 2026-12-14 (the owner, a halberd over the shoulder held by the left hand far down the haft):
// the haft from the butt to the middle in the zone slings it, wherever the hand is.
void TestStretch() {
    const tg::Body b = Standing();
    const bs::Config c;
    float hand[3], a[3], bb[3];
    ChestPoint(b, 25.0f, 20.0f, -10.0f, hand);  // the left hand in front, low
    Check("stretch: the hand far from the spot", bs::ZoneDistance(b, hand) < 0.0f);
    // A halberd laid over the right shoulder: the butt behind and above it, the middle in front.
    ChestPoint(b, -40.0f, -20.0f, 45.0f, a);
    ChestPoint(b, 30.0f, 0.0f, 10.0f, bb);
    const float st = bs::StretchZoneDistance(b, a, bb);
    Check("stretch: its haft passes the spot", st >= 0.0f && bs::InZone(c, st));
    Check("stretch: the nearer of the two counts", Near(bs::LetGoDistance(-1.0f, st), st, 1e-4f) &&
                                                       Near(bs::LetGoDistance(30.0f, 5.0f), 5.0f, 1e-4f) &&
                                                       Near(bs::LetGoDistance(4.0f, 9.0f), 4.0f, 1e-4f) &&
                                                       bs::LetGoDistance(-1.0f, -1.0f) < 0.0f);
    Check("stretch: slung", bs::OnLetGo(c, true, bs::LetGoDistance(-1.0f, st), 15.0f) == bs::LetGo::Sling);
    // Held out in front: the haft nowhere near.
    ChestPoint(b, 30.0f, -10.0f, -20.0f, a);
    ChestPoint(b, 90.0f, -10.0f, -10.0f, bb);
    Check("stretch: in front, not", bs::StretchZoneDistance(b, a, bb) < 0.0f);
    Check("stretch: nothing", bs::StretchZoneDistance(b, nullptr, bb) < 0.0f);
    // Why a let-go was not slung, for the log.
    bs::Config off;
    off.on = false;
    Check("why: off", bs::MissWhy(off, true, 5.0f, 10.0f) != nullptr);
    Check("why: not the grip", bs::MissWhy(c, false, 5.0f, 10.0f) != nullptr);
    Check("why: nowhere", Why(bs::MissWhy(c, true, -1.0f, 10.0f)).find("behind") != std::string::npos);
    Check("why: out of the zone", Why(bs::MissWhy(c, true, c.reach + 5.0f, 10.0f)) == "out of the zone");
    Check("why: too fast", Why(bs::MissWhy(c, true, 5.0f, c.slow + 100.0f)).find("fast") != std::string::npos);
    // The owner's halberd let-gos of 12-14 (bout log 15:16): the haft 22 and 27 cm from the spot,
    // "out of the zone" at 22; slung at 32.
    Check("why: the 12-14 halberd misses now sling", bs::MissWhy(c, true, 22.0f, 61.0f) == nullptr &&
                                                         bs::MissWhy(c, true, 26.0f, 13.0f) == nullptr);
    Check("why: none, it slings", bs::MissWhy(c, true, 5.0f, 10.0f) == nullptr &&
                                      bs::OnLetGo(c, true, 5.0f, 10.0f) == bs::LetGo::Sling);
    // Every pole-class enemy weapon slings (spear, halberd, pike, glaive, bladed staff) as a pole.
    for (int type : {15, 16, 48, 53, 59}) {
        const auto f = tsv::foreignweapon::Make(type, -115.0f, 140.0f);
        Check("stretch: a pole class hangs across the back",
              f.ok && bs::HangOf(f.pole, f.heavy, f.shield) == bs::Hang::Diagonal);
    }
}

// The belt's gadgets on the armour (BeltSurface.h): a ray from the hips to the surface of his
// armoured body (SwordBody.h's capsules), the gadget out along its normal.
namespace bsf = tsv::beltsurface;
void TestArmour() {
    // A vertical capsule round the hips, 20 cm: the ray from its axis leaves it at 20.
    bsf::Capsule c;
    c.a[2] = 60.0f;
    c.b[2] = 130.0f;
    c.radius = 20.0f;
    const float from[3] = {0.0f, 0.0f, 90.0f}, way[3] = {0.0f, -1.0f, 0.0f};
    bsf::Hit h = bsf::Surface(from, way, &c, 1);
    Check("armour: the surface found", h.ok && Near(h.along, 20.0f, 0.05f) && Near(h.at[1], -20.0f, 0.05f));
    Check("armour: its normal out", Near(h.normal[1], -1.0f, 1e-3f));
    float at[3], out[3];
    Check("armour: the gadget out along it by its depth and the pad",
          bsf::PlaceOn(h, 3.0f, at, out) && Near(at[1], -20.0f - 3.0f - bsf::kPad, 0.06f) && Near(out[1], -1.0f, 1e-3f));
    // Thicker armour (a wider capsule): the gadget moves out with it, never inside.
    c.radius = 26.0f;
    h = bsf::Surface(from, way, &c, 1);
    Check("armour: thick armour, the gadget further out",
          bsf::PlaceOn(h, 3.0f, at, out) && Near(at[1], -26.0f - 3.0f - bsf::kPad, 0.06f));
    // Two capsules: the outer surface counts (the skirt over the torso).
    bsf::Capsule two[2] = {c, c};
    two[1].a[1] = two[1].b[1] = -10.0f;
    two[1].radius = 22.0f;
    h = bsf::Surface(from, way, two, 2);
    Check("armour: the outermost of two", h.ok && h.capsule == 1 && Near(h.along, 32.0f, 0.05f));
    // A slanted normal (the ray off the axis) is made level: it hangs upright.
    const float high[3] = {0.0f, 0.0f, 128.0f};
    bsf::Capsule cap = c;
    cap.b[2] = 120.0f;
    h = bsf::Surface(high, way, &cap, 1);
    Check("armour: a slanted normal made level",
          h.ok && bsf::PlaceOn(h, 3.0f, at, out) && Near(out[2], 0.0f, 1e-4f) && Near(out[1], -1.0f, 1e-3f));
    Check("armour: no capsules, nothing", !bsf::Surface(from, way, &c, 0).ok);
    bsf::Capsule none;
    Check("armour: an unknown capsule is left out", !bsf::Surface(from, way, &none, 1).ok);
    // A real build of his body: the belt's three places land on it, out of it, apart.
    tsv::swordbody::Joints j;
    j.torso = true;
    j.hips[2] = 98.0f;
    j.chest[2] = 129.0f;
    j.legs = true;
    for (int side = 0; side < 2; ++side) {
        const float y = side == 0 ? 9.0f : -9.0f;
        const float leg[3][3] = {{0.0f, y, 92.0f}, {2.0f, y, 52.0f}, {0.0f, y, 10.0f}};
        std::memcpy(j.leg[side], leg, sizeof(leg));
    }
    tsv::swordbody::Capsule all[tsv::swordbody::kMostCapsules];
    tsv::swordbody::Build(j, all, tsv::swordbody::Armour());
    bsf::Capsule caps[6];
    int n = 0;
    for (const int part : {tsv::swordbody::kTorsoLeft, tsv::swordbody::kTorsoRight, tsv::swordbody::kSkirtLeft,
                           tsv::swordbody::kSkirtRight, tsv::swordbody::kThighLeft, tsv::swordbody::kThighRight}) {
        std::memcpy(caps[n].a, all[part].a, sizeof(caps[n].a));
        std::memcpy(caps[n].b, all[part].b, sizeof(caps[n].b));
        caps[n++].radius = all[part].radius;
    }
    const tg::Body b = Standing();
    tg::Frame belt;
    tg::AnchorFrame(b, tg::Anchor::Belt, &belt);
    float placed[3][3];
    const tg::Item items[3] = {tg::Item::Gourd, tg::Item::Smoke, tg::Item::Sticky};
    bool all3 = true;
    for (int i = 0; i < 3; ++i) {
        const tg::Place& pl = tg::kPlaces[static_cast<int>(items[i])];
        float f[3] = {j.hips[0], j.hips[1], j.hips[2] + pl.offset[2]}, w[3] = {pl.offset[0], pl.offset[1], 0.0f};
        const float wl = std::sqrt(w[0] * w[0] + w[1] * w[1]);
        w[0] /= wl;
        w[1] /= wl;
        const bsf::Hit hit = bsf::Surface(f, w, caps, n);
        float o[3];
        all3 = all3 && bsf::PlaceOn(hit, bsf::HalfDepth(items[i] == tg::Item::Gourd), placed[i], o);
        bool outside = true;
        for (int c = 0; c < n; ++c) outside = outside && !bsf::Inside(placed[i], caps[c]);
        Check("armour: each belt gadget outside his armour", outside);
    }
    Check("armour: the three placed", all3);
    Check("armour: still right to left, apart",
          placed[0][1] < placed[1][1] && placed[1][1] < placed[2][1] && Dist(placed[0], placed[1]) > 8.0f &&
              Dist(placed[1], placed[2]) > 8.0f);
    // Smoothing: eased, a jump at once.
    bsf::Smooth sm;
    const float p0[3] = {0, 0, 0}, p1[3] = {2, 0, 0}, p2[3] = {40, 0, 0};
    float o[3];
    sm.Update(p0, 0.011f, o);
    sm.Update(p1, 0.011f, o);
    Check("smooth: eased toward it", o[0] > 0.0f && o[0] < 2.0f);
    sm.Update(p2, 0.011f, o);
    Check("smooth: a jump taken at once", Near(o[0], 40.0f, 1e-4f));
    // Running widens the reach: none walking, more running, capped.
    Check("run: walking, as it is", bsf::RunScale(100.0f) == 1.0f && bsf::RunScale(NAN) == 1.0f);
    Check("run: running, wider", bsf::RunScale(350.0f) > 1.1f && bsf::RunScale(350.0f) < 1.4f);
    Check("run: sprinting, at most", Near(bsf::RunScale(900.0f), 1.0f + bsf::kRunMost, 1e-4f));
}

void TestGripHold() {
    tsv::foreignweapon::GripHold h;
    // A take by a press: the grip held, then let go.
    Check("grip: held", !h.Update(1, true, true, 0));
    Check("grip: let go", h.Update(1, false, true, 11) && !h.watchdog());
    // 2026-12-17: whatever comes into an open hand is let go at once, never kept waiting.
    Check("grip: a new one into an open hand: let go", h.Update(2, false, true, 22));
}

void TestHolder() {
    using tsv::foreignweapon::Holder;
    using tsv::foreignweapon::Phase;
    Holder h;
    Check("holder: a take", h.Ask(0x1000, 1, tsv::weapon::Grip::Forward, 10.0f) && h.Taken() && h.Arrived());
    Check("holder: slung while held", h.Slung() && h.phase() == Phase::Idle && h.weapon() == 0);
    Check("holder: slung only when held", !h.Slung());
    Check("holder: back into the left hand, coming",
          h.Resume(0x2000, 0, tsv::weapon::Grip::Reverse, 40.0f) && h.phase() == Phase::Coming && h.touched() &&
              h.side() == 0 && h.weapon() == 0x2000);
    Check("holder: not while busy", !h.Resume(0x3000, 1, tsv::weapon::Grip::Forward, 40.0f));
    Check("holder: not handed over while coming", !h.HandOver(1));
    Check("holder: let go as any", h.Let() && h.phase() == Phase::Letting);
    Holder two;
    Check("holder: a pole in two hands, the main lets go: the other keeps it",
          two.Ask(0x4000, 0, tsv::weapon::Grip::Forward, 10.0f) && two.Taken() && two.Arrived() && two.HandOver(1) &&
              two.side() == 1 && two.phase() == Phase::Held && two.weapon() == 0x4000);
    Check("holder: not to the same hand", !two.HandOver(1));
}

}  // namespace

int main() {
    TestConfig();
    TestZone();
    TestLetGo();
    TestHang();
    TestShieldOnBack();
    TestBelt();
    TestNeighbours();
    TestRecord();
    TestStretch();
    TestArmour();
    TestGripHold();
    TestHolder();
    std::printf("backslot_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
