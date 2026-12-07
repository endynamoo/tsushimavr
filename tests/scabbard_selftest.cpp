// Offline checks for the katana's scabbard and the tanto's sheath as physical things and as
// weapons (src/game/Scabbard.h, SwordBody.h's extra capsules, Tanto.h's wider mouth). Run:
//   build\bin\scabbard_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/HeldBlade.h"
#include "game/Scabbard.h"
#include "game/SwordBody.h"
#include "game/Tanto.h"

using namespace tsv;
using namespace tsv::scabbard;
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
constexpr float kSheathDropTest = 35.0f;  // tanto.txt `sheathdrop`
constexpr float kHandZ = 1.75f;
constexpr float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

// A frame at `at` with its +Z along `way` (a unit vector).
void Frame(const float at[3], const float way[3], float out[16]) {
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
        out[12 + k] = at[k];
    }
    out[3] = out[7] = out[11] = 0.0f;
    out[15] = 1.0f;
}

// A sword whose hand point is at `hand`, its blade along `way`.
void Sword(const float hand[3], const float way[3], float out[16]) {
    const float at[3] = {hand[0] - way[0] * kHandZ, hand[1] - way[1] * kHandZ,
                         hand[2] - way[2] * kHandZ};
    Frame(at, way, out);
}

float Into(const float sword[16], const sb::Shape& shape, const sb::Correction& fix,
           const sb::Capsule* caps, int count) {
    float pivot[3];
    bt::ToWorld(shape.hand, sword, pivot);
    // Along the whole blade, 1 cm apart, not only at its places.
    float most = 0.0f;
    const float from = shape.local[0][2], to = shape.local[sb::kSamples - 1][2];
    for (float z = from; z <= to; z += 1.0f) {
        const float local[3] = {0.0f, 0.0f, z};
        float p[3], q[3];
        bt::ToWorld(local, sword, p);
        bt::Place(fix, pivot, p, q);
        for (int c = 0; c < count; ++c) {
            if (sb::Present(caps[c])) {
                most = std::fmax(most, caps[c].radius + shape.radius[1] - sb::FromAxis(q, caps[c]));
            }
        }
    }
    return most;
}

// A blade moved sideways (+X) into whatever is at x = 0, held level along -Y. Returns how
// deep it went at worst, and whether it touched.
float SwingInto(const sb::Capsule* caps, const sb::Capsule* skip, int skipCount, bool* touched,
                uint32_t* met) {
    const sb::Shape shape = sb::Straight(kHandZ);
    sb::Stopper stopper;
    const float way[3] = {0, -1, 0};
    float worst = 0.0f;
    *touched = false;
    *met = 0;
    for (int step = 0; step <= 40; ++step) {
        const float hand[3] = {-30.0f + step, 20.0f, 100.0f};
        float sword[16];
        Sword(hand, way, sword);
        const sb::Correction fix = stopper.Update(sword, shape, caps, sb::kMostCapsules, skip,
                                                  skipCount, true, kDt, bt::kTurnLength);
        worst = std::fmax(worst, Into(sword, shape, fix, caps, sb::kMostCapsules));
        *touched = *touched || stopper.touching();
        *met |= stopper.met();
    }
    return worst;
}

void TestConfig() {
    Config c = Parse("");
    Check("config: on by default", c.on && c.block && c.hits && c.blunt == 0.15f &&
                                       c.sheath == 0.08f && c.poke == 0.3f && c.speed == 250.0f);
    c = Parse("blunt 0.2\nsheath 0.1 poke 0.5, speed 400");
    Check("config: words", c.blunt == 0.2f && c.sheath == 0.1f && c.poke == 0.5f && c.speed == 400.0f);
    c = Parse("blunt 9 speed 5 poke x");
    Check("config: out of range keeps the default", c.blunt == 0.15f && c.speed == 250.0f &&
                                                        c.poke == 0.3f);
    c = Parse("noblock");
    Check("config: noblock", !Blocks(c) && Hits(c));
    c = Parse("nohits");
    Check("config: nohits", Blocks(c) && !Hits(c));
    c = Parse("OFF");
    Check("config: off is no weapon", !Blocks(c) && !Hits(c));
}

void TestDamage() {
    const Config c;
    Check("damage: the katana's scabbard 0.15", std::fabs(Amount(100.0f, Kind::Katana, false, c) - 15.0f) < 1e-3f);
    Check("damage: its poke 0.3", std::fabs(Amount(100.0f, Kind::Katana, true, c) - 30.0f) < 1e-3f);
    Check("damage: the tanto's sheath 0.08", std::fabs(Amount(100.0f, Kind::Tanto, false, c) - 8.0f) < 1e-3f);
    Check("damage: its poke more, less than the scabbard's",
          Amount(100.0f, Kind::Tanto, true, c) > 8.0f && Amount(100.0f, Kind::Tanto, true, c) < 30.0f);
    Check("damage: nothing for nothing", Amount(NAN, Kind::Katana, false, c) == 0.0f &&
                                             Amount(100.0f, Kind::Katana, false, Parse("blunt 0")) == 0.0f);
    const float from[3] = {0, 0, 0}, to[3] = {0, 0, 80};
    const float along[3] = {0, 30, 500}, across[3] = {500, 0, 0}, back[3] = {0, 0, -500};
    Check("poke: along its axis, the far end first", IsPoke(along, from, to));
    Check("poke: a swing across is no poke", !IsPoke(across, from, to));
    Check("poke: pulled back is no poke", !IsPoke(back, from, to));
    Swing s;
    s.Update(100.0f, c);
    Check("swing: too slow to hit", !s.May(7));
    s.Update(300.0f, c);
    Check("swing: fast enough", s.May(7));
    s.Hit(7);
    Check("swing: each enemy once a swing", !s.May(7) && s.May(8));
    s.Update(200.0f, c);  // slower, still the same swing
    Check("swing: still the same swing", !s.May(7));
    s.Update(50.0f, c);
    s.Update(300.0f, c);
    Check("swing: a new swing hits him again", s.May(7) && s.number() == 1);
}

void TestCapsules() {
    const float at[3] = {0, 0, 100}, down[3] = {0, 0, -1};
    float frame[16];
    Frame(at, down, frame);
    sb::Capsule k[kKatanaPieces];
    KatanaCapsules(frame, 0.0f, nativedraw::kLevel, k);
    Check("capsules: the scabbard, two along it", sb::Present(k[0]) && sb::Present(k[1]) &&
                                                     k[0].radius == kKatanaRadius);
    Check("capsules: from its mouth to its end",
          std::fabs(k[0].a[2] - (100 - kKatanaFrom)) < 1e-3f &&
              std::fabs(k[1].b[2] - (100 - kKatanaTo)) < 1e-3f);
    KatanaCapsules(frame, nativedraw::kCurve, nativedraw::kLevel, k);
    Check("capsules: along its curve", std::fabs(k[1].b[0]) > 1.0f);
    sb::Capsule t;
    TantoCapsule(frame, 26.0f, &t);
    Check("capsules: the tanto's sheath, smaller", sb::Present(t) && t.radius < kKatanaRadius &&
                                                       std::fabs(t.b[2] - (100 - 28.0f)) < 1e-3f);
}

// The katana's blade swung into the scabbard: it stops on the near side.
void TestBladeStopsAtScabbard() {
    sb::Capsule caps[sb::kMostCapsules] = {};
    const float at[3] = {0, 0, 140}, down[3] = {0, 0, -1};
    float frame[16];
    Frame(at, down, frame);
    KatanaCapsules(frame, 0.0f, nativedraw::kLevel, &caps[sb::kScabbardNear]);
    bool touched = false;
    uint32_t met = 0;
    const float worst = SwingInto(caps, nullptr, 0, &touched, &met);
    Check("scabbard: the blade stops at it", touched && worst < 0.3f);
    Check("scabbard: it was the scabbard",
          (met & ((1u << sb::kScabbardNear) | (1u << sb::kScabbardFar))) != 0);
    // Its path (the body's skip, 7 cm round it) leaves his body out there, never the scabbard.
    sb::Capsule skip[1];
    const float a[3] = {0, 0, 140}, b[3] = {0, 0, 50};
    sb::Set(a, b, sb::kScabbardRoom, &skip[0]);
    const float worstSkip = SwingInto(caps, skip, 1, &touched, &met);
    Check("scabbard: its path does not leave it out", touched && worstSkip < 0.3f);
    // But his body there is left out, as before.
    sb::Capsule body[sb::kMostCapsules] = {};
    sb::Set(a, b, 3.0f, &body[sb::kTorsoLeft]);
    SwingInto(body, skip, 1, &touched, &met);
    Check("scabbard: his body at its path is still left out", !touched);
}

// The tanto's sheath, and the katana's blade against it.
void TestBladeStopsAtSheath() {
    sb::Capsule caps[sb::kMostCapsules] = {};
    const float at[3] = {0, 0, 120}, down[3] = {0, 0, -1};
    float frame[16];
    Frame(at, down, frame);
    TantoCapsule(frame, 26.0f, &caps[sb::kSheath]);
    bool touched = false;
    uint32_t met = 0;
    const float worst = SwingInto(caps, nullptr, 0, &touched, &met);
    Check("sheath: the blade stops at it", touched && worst < 0.3f &&
                                               (met & (1u << sb::kSheath)) != 0);
}

// Blade against blade: the other blade where it lies stops the one in the hand.
void TestBladeAgainstBlade() {
    sb::Capsule caps[sb::kMostCapsules] = {};
    const float at[3] = {0, 0, 130}, down[3] = {0, 0, -1};
    float frame[16];
    Frame(at, down, frame);
    const heldblade::Spec tantoSpec = heldblade::Tanto(-5.0f, 36.0f, 2.5f, 0.35f);
    BladeCapsule(frame, tantoSpec.guard, tantoSpec.tip, tantoSpec.bladeRadius,
                 &caps[sb::kOtherBlade]);
    bool touched = false;
    uint32_t met = 0;
    const float worst = SwingInto(caps, nullptr, 0, &touched, &met);
    Check("blades: the katana stops at the tanto's blade", touched && worst < 0.3f &&
                                                               (met & (1u << sb::kOtherBlade)) != 0);
    // And the tanto's blade (its own shape) at the katana lying there.
    sb::Capsule other[sb::kMostCapsules] = {};
    const heldblade::Spec katana = heldblade::Katana(0.0f);
    BladeCapsule(frame, katana.guard, katana.tip, katana.bladeRadius, &other[sb::kOtherBlade]);
    const sb::Shape shape = heldblade::BodyShape(tantoSpec);
    sb::Stopper stopper;
    const float way[3] = {0, -1, 0};
    float deepest = 0.0f;
    bool hit = false;
    for (int step = 0; step <= 40; ++step) {
        const float hand[3] = {-30.0f + step, 10.0f, 100.0f};
        float sword[16];
        const float place[3] = {hand[0], hand[1] + shape.hand[2], hand[2]};
        Frame(place, way, sword);
        const sb::Correction fix = stopper.Update(sword, shape, other, sb::kMostCapsules,
                                                  nullptr, 0, true, kDt, bt::kTurnLength);
        deepest = std::fmax(deepest, Into(sword, shape, fix, other, sb::kMostCapsules));
        hit = hit || stopper.touching();
    }
    Check("blades: the tanto stops at the katana's blade", hit && deepest < 0.3f);
}

// A blade lined up with its own sheath's mouth goes in; turned, or off to the side, it does not.
void TestMouth() {
    const float mouth[3] = {0, 0, 100}, down[3] = {0, 0, -1};
    float sheath[16];
    Frame(mouth, down, sheath);
    const float tip[3] = {0, 0, 85};
    float blade[16];
    const float above[3] = {0, 0, 100 + 85 - 5};  // the tip 5 cm inside
    Frame(above, down, blade);
    Check("mouth: in line, the tip just inside: open",
          MouthOpen(blade, tip, sheath, kKatanaTo, kKatanaRadius));
    const float before[3] = {0, 0, 100 + 85 + 8};  // the tip 8 cm in front of the mouth
    Frame(before, down, blade);
    Check("mouth: in line, the tip in front of it: open",
          MouthOpen(blade, tip, sheath, kKatanaTo, kKatanaRadius));
    const float side[3] = {12, 0, 100 + 85 - 5};
    Frame(side, down, blade);
    Check("mouth: 12 cm to the side: shut", !MouthOpen(blade, tip, sheath, kKatanaTo, kKatanaRadius));
    const float across[3] = {1, 0, 0};
    const float at[3] = {-85, 0, 95};
    Frame(at, across, blade);
    Check("mouth: across it: shut", !MouthOpen(blade, tip, sheath, kKatanaTo, kKatanaRadius));
    const float wrong[3] = {0, 0, 1};
    const float under[3] = {0, 0, 100 - 85 + 20};
    Frame(under, wrong, blade);
    Check("mouth: the wrong way round: shut", !MouthOpen(blade, tip, sheath, kKatanaTo, kKatanaRadius));
    // The curved katana in its curved scabbard, deep inside: still open.
    float curved[16];
    Frame(mouth, down, curved);
    const float r = nativedraw::kCurve, l = nativedraw::kLevel;
    const float bentTip[3] = {0, nativedraw::CurveY(85.0f, r, l), 85.0f};
    Frame(above, down, blade);
    // The blade 80 cm in: its frame is the scabbard's, moved 5 cm back along it.
    float inside[16];
    std::memcpy(inside, curved, sizeof(inside));
    inside[14] += 5.0f;
    Check("mouth: the curved katana inside its curved scabbard: open",
          MouthOpen(inside, bentTip, curved, kKatanaTo, kKatanaRadius, r, l));

    // Through the stop: its own sheath left out (the caller's rule), the blade goes in along
    // it; the other's sheath still stops it.
    sb::Capsule caps[sb::kMostCapsules] = {};
    TantoCapsule(sheath, 26.0f, &caps[sb::kSheath]);
    const heldblade::Spec spec = heldblade::Tanto(-5.0f, 26.0f, 2.5f, 0.35f);
    const sb::Shape shape = heldblade::BodyShape(spec);
    sb::Stopper stopper;
    bool everOpen = true, touched = false;
    for (int step = 0; step <= 30; ++step) {
        // The tanto's frame: its guard at 0, the tip at 26, coming down into the mouth.
        const float place[3] = {0.0f, 0.0f, 136.0f - static_cast<float>(step)};
        float frame[16];
        Frame(place, down, frame);
        const float tantoTip[3] = {0, 0, spec.tip};
        const bool open = MouthOpen(frame, tantoTip, sheath, 26.0f + kTantoMore, kTantoRadius);
        everOpen = everOpen && open;
        sb::Capsule now[sb::kMostCapsules];
        std::memcpy(now, caps, sizeof(now));
        if (open) {
            now[sb::kSheath] = sb::Capsule();
        }
        stopper.Update(frame, shape, now, sb::kMostCapsules, nullptr, 0, true, kDt,
                       bt::kTurnLength);
        touched = touched || stopper.touching();
    }
    Check("mouth: the tanto goes into its own sheath, never stopped", everOpen && !touched);
}

// Sheathing still works for both: the tanto's normal mouth, and the wider one with its sheath
// held (the katana's own is NativeDraw.h's, tested in native_draw_selftest, and its stop is off
// near the mouth: draw.nearMouth).
tanto::Draw::Input Step(bool grip, bool take, float handZ) {
    tanto::Draw::Input in;
    in.dt = 1.0f / 72.0f;
    in.known = true;
    in.grip = grip;
    in.take = take;
    in.handValid = true;
    in.hand[2] = handZ;
    in.length = 26.0f;
    return in;
}

tanto::Draw Drawn() {
    tanto::Draw d;
    d.Update(Step(true, true, 0.0f));
    d.Update(Step(true, false, -20.0f));
    for (int i = 0; i < 20; ++i) {
        d.Update(Step(true, false, -30.0f));
    }
    return d;
}

void TestSheathing() {
    tanto::Draw d = Drawn();
    tanto::Draw::Input in = Step(true, false, -30.0f);
    in.bladeKnown = true;
    in.tip[2] = 0.5f;
    in.along[2] = 0.95f;
    Check("sheathe: the tanto at its mouth goes in as before",
          d.Update(in).state == tanto::State::Inserting);
    // 9 cm off and turned 80 degrees: refused on the belt, taken with the sheath held.
    tanto::Draw e = Drawn();
    in = Step(true, false, -30.0f);
    in.bladeKnown = true;
    in.tip[0] = 9.0f;
    in.tip[2] = 5.0f;
    in.along[2] = 0.17f;
    in.along[0] = 0.98f;
    Check("sheathe: off and turned, on the belt: refused", e.Update(in).state == tanto::State::Held);
    in.sheathHeld = true;
    Check("sheathe: held, but not away from the mouth since it was drawn: refused",
          e.Update(in).state == tanto::State::Held);
    {
        tanto::Draw::Input away = in;
        away.tip[0] = 30.0f;  // well away from the mouth first: armed
        e.Update(away);
    }
    Check("sheathe: the same with the sheath held, once away: it goes in",
          e.Update(in).state == tanto::State::Inserting);
    tanto::Draw f = Drawn();
    in.tip[0] = 20.0f;
    Check("sheathe: held, but 20 cm off: refused", f.Update(in).state == tanto::State::Held);
}

// Tonight's rule (2026-12-06, the katana's in NativeDraw.h: "if you hold the katana by the
// holster with the scabbard empty, it will instantly sheath"): holding the sheath next to the
// drawn tanto never puts it away by itself; only a tip that points into the mouth goes in.
void TestHeldSheathNeverBySelf() {
    // Turned 100 degrees, its tip at the mouth, held a long time: never in, never the escape.
    tanto::Draw d = Drawn();
    tanto::Draw::Input in = Step(true, false, -30.0f);
    in.bladeKnown = true;
    in.sheathHeld = true;
    in.tip[2] = 1.0f;
    in.along[2] = -0.17f;
    in.along[0] = 0.98f;
    bool stayed = true;
    for (int i = 0; i < 300; ++i) {  // 4 s
        const tanto::Draw::Output out = d.Update(in);
        stayed = stayed && out.state == tanto::State::Held;
    }
    Check("held sheath: a tanto turned past 90 degrees at the mouth stays in the hand (4 s)", stayed);
    // In line at the mouth the image the sheath is taken: not in, until away or 0.7 s.
    tanto::Draw e = Drawn();
    {
        tanto::Draw::Input away = Step(true, false, -30.0f);
        away.bladeKnown = true;
        away.tip[0] = 40.0f;
        e.Update(away);  // armed on the belt
    }
    in.along[0] = 0.0f;
    in.along[2] = 0.95f;
    in.tip[2] = 0.5f;
    in.sheathTaken = true;
    Check("held sheath: taken with the tip at the mouth: not in", e.Update(in).state == tanto::State::Held);
    in.sheathTaken = false;
    Check("held sheath: the next image still not", e.Update(in).state == tanto::State::Held);
    tanto::State state = tanto::State::Held;
    int images = 1;
    while (state == tanto::State::Held && images < 200) {
        state = e.Update(in).state;
        ++images;
    }
    Check("held sheath: held still in line, it goes in after about 0.7 s",
          state == tanto::State::Inserting && images >= 45 && images <= 60);
    // On the belt nothing changed: in line at the mouth, it goes in at once.
    tanto::Draw f = Drawn();
    tanto::Draw::Input belt = Step(true, false, -30.0f);
    belt.bladeKnown = true;
    belt.tip[2] = 0.5f;
    belt.along[2] = 0.95f;
    Check("belt: in line at the mouth goes in at once, as before",
          f.Update(belt).state == tanto::State::Inserting);
}

void TestLeftChoice() {
    LeftReach r;
    r.scabbard = 10.0f;
    r.scabbardFree = true;
    r.sheath = 60.0f;
    r.sheathFree = true;
    Check("left: the scabbard near", ChooseLeft(r) == LeftPick::Scabbard);
    r.scabbard = 50.0f;
    r.sheath = 6.0f;
    Check("left: the sheath near", ChooseLeft(r) == LeftPick::Sheath);
    r.sheathFree = false;
    Check("left: the sheath not free: nothing", ChooseLeft(r) == LeftPick::None);
    r.sheathFree = true;
    r.scabbard = 6.0f;
    r.sheath = 6.0f * kSheathReach / r.scabbardReach;  // as far into each reach
    Check("left: a tie goes to the katana's scabbard", ChooseLeft(r) == LeftPick::Scabbard);
    r.scabbard = 50.0f;
    r.sheath = 10.0f;
    r.gadget = 2.0f;
    r.gadgetReach = 12.0f;
    r.gadgetFree = true;
    Check("left: a gadget much nearer wins", ChooseLeft(r) == LeftPick::Gadget);
    r.gadget = 10.0f * 12.0f / kSheathReach;
    Check("left: a tie with a gadget goes to the sheath", ChooseLeft(r) == LeftPick::Sheath);
    r.bow = 5.0f;
    r.bowReach = 10.0f;
    r.bowFree = true;
    r.gadgetFree = false;
    r.sheath = 5.0f * kSheathReach / 10.0f;
    Check("left: a tie with the bow goes to the sheath", ChooseLeft(r) == LeftPick::Sheath);
}

void TestHold() {
    SheathHold hold;
    SheathHold::Input in;
    in.dt = 1.0f / 72.0f;
    in.homeValid = true;
    const float home[3] = {10, -15, 95}, down[3] = {0, 0, -1};
    Frame(home, down, in.home);
    in.handValid = true;
    const float handAt[3] = {12, -12, 97}, fingers[3] = {0, 1, 0};
    Frame(handAt, fingers, in.hand);
    SheathHold::Output out = hold.Update(in);
    Check("hold: resting, where it rests", !out.held && !out.moved &&
                                               std::memcmp(out.pose, in.home, sizeof(out.pose)) == 0);
    in.grip = true;
    in.take = true;
    out = hold.Update(in);
    Check("hold: taken, not moved yet", out.held && out.taken && out.off < 1e-3f);
    in.take = false;
    in.hand[12] += 10.0f;
    in.hand[14] += 5.0f;
    out = hold.Update(in);
    Check("hold: it moves with the hand", out.held && out.moved &&
                                              std::fabs(out.pose[12] - (home[0] + 10)) < 1e-3f &&
                                              std::fabs(out.pose[14] - (home[2] + 5)) < 1e-3f);
    in.hand[12] += 200.0f;
    out = hold.Update(in);
    Check("hold: no further than its tether", out.held && std::fabs(out.off - kTether) < 1e-2f);
    // Its joint moved with it: the sheath's thing on the moved joint is where it is held.
    const float jointAt[3] = {5, -10, 98};
    const float jointWay[3] = {0, 0.6f, -0.8f};
    float joint[16], offset[16], homeThing[16], moved[16], thing[16];
    Frame(jointAt, jointWay, joint);
    nativesword::Carry(in.home, joint, kIdentity, offset);  // its thing = offset * joint
    nativedraw::Compose(offset, joint, homeThing);
    Check("hold: its joint moved", MovedJoint(joint, homeThing, out.pose, moved));
    nativedraw::Compose(offset, moved, thing);
    float worst = 0.0f;
    for (int i = 0; i < 16; ++i) {
        worst = std::fmax(worst, std::fabs(thing[i] - out.pose[i]));
    }
    Check("hold: its thing on the moved joint is where it is held", worst < 1e-3f);
    // Let go: back to the belt.
    in.grip = false;
    out = hold.Update(in);
    Check("hold: let go", out.released && !out.held && out.moved);
    for (int i = 0; i < 200; ++i) {
        out = hold.Update(in);
    }
    Check("hold: back on the belt", !out.moved && out.off < 0.05f);
    // Taken again, then the game takes Jin: let go.
    in.grip = in.take = true;
    in.hand[12] = handAt[0];
    hold.Update(in);
    in.take = false;
    in.away = true;
    out = hold.Update(in);
    Check("hold: away lets go", out.released && !out.held);
    // A take without the pick takes nothing.
    SheathHold other;
    in.away = false;
    in.take = false;
    out = other.Update(in);
    Check("hold: a grip without the pick takes nothing", !out.held);
}

// The owner, 2026-12-06: "tanto scabbard should also be grippable and droppable".
void TestSheathDrop() {
    const float down[3] = {0, 0, -1}, fingers[3] = {0, 1, 0};
    const float home[3] = {10, -15, 95}, handAt[3] = {12, -12, 97};
    SheathHold hold;
    SheathHold::Input in;
    in.dt = 1.0f / 72.0f;
    in.homeValid = true;
    Frame(home, down, in.home);
    in.handValid = true;
    in.side = 1;  // the right hand
    Frame(handAt, fingers, in.hand);
    in.dropFrom = kSheathDropTest;
    in.grip = in.take = true;
    SheathHold::Output out = hold.Update(in);
    Check("sheath drop: the right hand takes it", out.held && out.taken && out.side == 1);
    in.take = false;
    in.hand[12] += 80.0f;  // no tether with a drop
    out = hold.Update(in);
    Check("sheath drop: held 80 cm out, no tether", out.held && std::fabs(out.off - 80.0f) < 0.1f);
    // The other hand's grip says nothing about it.
    SheathHold::Input other = in;
    other.side = 0;
    other.grip = false;
    out = hold.Update(other);
    Check("sheath drop: the other hand's grip does not let it go", out.held && out.side == 1);
    // Lost for a moment: kept where it was.
    in.handValid = false;
    out = hold.Update(in);
    Check("sheath drop: the hand lost a moment: still held", out.held);
    in.handValid = true;
    in.grip = false;
    out = hold.Update(in);
    Check("sheath drop: let go 80 cm from the belt: it falls",
          out.dropped && !out.held && out.onGround && out.moved && !out.released);
    // Where it lies is the caller's (NativeDrop.h's fall).
    const float ground[3] = {60, 40, 2};
    const float flat[3] = {1, 0, 0};
    Frame(ground, flat, in.lying);
    in.lyingKnown = true;
    for (int i = 0; i < 100; ++i) {
        out = hold.Update(in);
    }
    Check("sheath drop: it lies where it fell, not back on the belt",
          out.onGround && out.moved && std::fabs(out.pose[12] - 60.0f) < 1e-3f);
    // A grip without the pull takes nothing; with it, the left hand takes it.
    in.grip = true;
    in.side = 0;
    out = hold.Update(in);
    Check("sheath drop: a grip without the pull leaves it", out.onGround && !out.held);
    in.pickUp = true;
    out = hold.Update(in);
    Check("sheath drop: pulled into the left hand", out.held && out.pickedUp && out.side == 0 &&
                                                        !out.onGround);
    in.pickUp = false;
    in.lyingKnown = false;
    // Brought back to its place and let go there: back on the body.
    std::memcpy(in.hand, in.home, sizeof(in.hand));
    hold.Update(in);
    in.hand[12] += 1.0f;  // near its place (its place in the hand is kept: a few cm)
    in.grip = false;
    out = hold.Update(in);
    Check("sheath drop: let go near the belt: back, not dropped", out.released && !out.dropped);
    for (int i = 0; i < 200; ++i) {
        out = hold.Update(in);
    }
    Check("sheath drop: back on the body", !out.moved && out.off < 0.05f && !out.onGround);
    // Dropped, then given back (a load, riding): on the belt.
    in.grip = in.take = true;
    in.side = 1;
    Frame(handAt, fingers, in.hand);
    hold.Update(in);
    in.take = false;
    in.hand[13] += 60.0f;
    hold.Update(in);
    in.grip = false;
    out = hold.Update(in);
    Check("sheath drop: dropped again", out.onGround);
    in.back = true;
    out = hold.Update(in);
    Check("sheath drop: given back", out.released && !out.onGround);
    in.back = false;
    for (int i = 0; i < 200; ++i) {
        out = hold.Update(in);
    }
    Check("sheath drop: given back, on the belt", !out.moved);
    // `away` (riding, death) never drops it: back.
    in.grip = in.take = true;
    Frame(handAt, fingers, in.hand);
    hold.Update(in);
    in.take = false;
    in.hand[13] += 60.0f;
    hold.Update(in);
    in.away = true;
    out = hold.Update(in);
    Check("sheath drop: away far from the belt goes back, never falls", out.released && !out.dropped);
    // What falls: straight, no point, its own length.
    const tsv::nativedrop::Body body = SheathBody(26.0f);
    Check("sheath drop: its body", !body.point && !body.curved && body.all.to > 26.0f &&
                                       body.all.from < 0.0f && body.balance > 0.0f);
}

}  // namespace

int main() {
    TestConfig();
    TestDamage();
    TestCapsules();
    TestBladeStopsAtScabbard();
    TestBladeStopsAtSheath();
    TestBladeAgainstBlade();
    TestMouth();
    TestSheathing();
    TestLeftChoice();
    TestHold();
    TestHeldSheathNeverBySelf();
    TestSheathDrop();
    std::printf("scabbard_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
