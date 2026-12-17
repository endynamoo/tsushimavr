// Offline checks for taking a dead enemy's sword (src/game/ForeignWeapon.h, enemy weapons E3,
// captures/ENEMY-WEAPONS-RESEARCH-2026-12-07.md, 2026-12-08):
// 1. enemy_weapons.txt's `take` words.
// 2. The def from the game's type and box: swords only, its numbers, ordered points.
// 3. The grips: the hand at its origin, forward and reverse, turned; FrameFromHand round trips;
//    the one grip rule (DecideGrip) on it.
// 4. The take's states: ask, take, glide, hold, let go, refused, gone; one at a time.
// 5. The rules while it is held: hands exclusive, death, riding, the grip; its blade's role.
// 6. Writing its place: the game's scale kept, its quaternion's way.
// 7. The glide's time.
// 8. Bout 239: a taken one is held for every gate of its hand (the fingers, the fist gate, the
//    pull's busy), and let go only as the katana is (GripHold): never while the grip is held.

#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/FistGate.h"
#include "game/ForcePull.h"
#include "game/ForeignWeapon.h"
#include "game/ShieldGuard.h"
#include "game/Unarmed.h"
#include "game/WeaponCollide.h"

using namespace tsv::foreignweapon;
using tsv::weapon::Grip;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL: %s\n", name);
    }
}
bool Near(float a, float b, float t) { return std::fabs(a - b) <= t; }

void TestWords() {
    using tsv::enemyweapons::ParseSwitch;
    const auto s = ParseSwitch(true, "take turn 90 slide -3 damage 1.2");
    Check("words: take implies pull", s.on && s.take && s.pull);
    Check("words: its numbers", s.turn == 90.0f && s.slide == -3.0f && Near(s.damage, 1.2f, 1e-6f));
    Check("words: off clears take", !ParseSwitch(true, "take off").take);
    Check("words: no file, no take", !ParseSwitch(false, "take").take);
    const auto bad = ParseSwitch(true, "take turn 400 slide 50 damage 9");
    Check("words: out of range ignored", bad.take && bad.turn == 0.0f && bad.slide == 0.0f && bad.damage == 0.0f);
    Check("words: pull alone does not take", !ParseSwitch(true, "pull").take);
    char text[400];
    Check("words: described", tsv::enemyweapons::DescribeSwitch(s, text, sizeof(text)) > 0 &&
                                  std::strstr(text, "TAKE") != nullptr);
}

void TestDef() {
    const Foreign k = Make(7, -20.0f, 86.0f);
    Check("def: a katana is taken", k.ok && Near(k.damage, 1.0f, 1e-6f) && k.def.spec.mass == 1.0f);
    const Foreign s = Make(8, -22.0f, 85.0f);
    Check("def: a saber is taken, 0.9 of the katana", s.ok && Near(s.damage, 0.9f, 1e-6f));
    Check("def: the elite sword and saber 9", Make(49, -20.0f, 90.0f).ok && Make(9, -18.0f, 80.0f).ok);
    Check("def: a spear is taken (P1)", Make(15, -115.0f, 140.0f).ok);
    Check("def: a halberd is taken (P1)", Make(16, -22.0f, 165.0f).ok);
    Check("def: a mace is taken (2026-12-12)", Make(33, -40.0f, 143.0f).ok);
    Check("def: a shield is taken (2026-12-12)", Make(17, -30.0f, 30.0f).ok);
    Check("def: a bow is not", !Make(10, -70.0f, 70.0f).ok);
    Check("def: a box too short", !Make(8, -5.0f, 10.0f).ok);
    Check("def: a box too long", !Make(8, -5.0f, 500.0f).ok);
    Check("def: a NaN box", !Make(8, NAN, 80.0f).ok);
    Check("def: damage from the file", Near(Make(8, -22.0f, 85.0f, 0.0f, 0.0f, 1.3f).damage, 1.3f, 1e-6f));
    bool ordered = true;
    for (int type : {7, 8, 9, 49}) {
        for (float low : {-40.0f, -22.0f, -8.0f, 2.0f}) {
            for (float slide : {-5.0f, 0.0f, 4.0f}) {
                const Foreign f = Make(type, low, 95.0f, 0.0f, slide);
                const auto& p = f.def.spec;
                ordered = ordered && f.ok && p.pommel < p.hand && p.hand < p.guard && p.guard < p.tip &&
                          p.swingFrom > p.hand && p.swingTo == p.tip && p.pommel >= kPommelMost;
                float last = -1e9f;
                for (int i = 0; i < tsv::swing::kPoints; ++i) {
                    const float z = SwingZ(f, i);
                    ordered = ordered && std::isfinite(z) && z > last;
                    last = z;
                }
                ordered = ordered && Near(last, 95.0f, 1e-4f);
            }
        }
    }
    Check("def: pommel < hand < guard < tip; the swing points rise to the tip", ordered);
    Check("def: its handle span", k.def.handle.from == k.def.spec.pommel && k.def.handle.to == k.def.spec.guard);
    Check("def: both grips, forward by default", k.def.grips[0].allowed && k.def.grips[1].allowed &&
                                                     k.def.defaultGrip == Grip::Forward);
    Check("def: no thumb slide-up (no scabbard)", !k.def.cls.thumbSlideUp);
    Check("def: named", std::strcmp(k.def.name, "an enemy's katana") == 0 &&
                            std::strcmp(s.def.name, "an enemy's saber") == 0);
}

// A rigid frame turned `a` round Z then `b` round X, at p.
void Frame(float a, float b, float x, float y, float z, float m[16]) {
    const float ca = std::cos(a), sa = std::sin(a), cb = std::cos(b), sb = std::sin(b);
    const float r[9] = {ca, sa, 0, -sa * cb, ca * cb, sb, sa * sb, -ca * sb, cb};
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) m[i * 4 + j] = r[i * 3 + j];
        m[i * 4 + 3] = 0.0f;
    }
    m[12] = x;
    m[13] = y;
    m[14] = z;
    m[15] = 1.0f;
}

void TestGrips() {
    const float mid = tsv::hilt::Middle(0.0f);
    float pose[16], at[3];
    GripPoseOf(false, 0.0f, 0.0f, pose);
    const float origin[3] = {0, 0, 0}, up[3] = {0, 0, 50};
    tsv::nativedraw::ToModel(origin, pose, at);
    Check("grips: forward, its origin at the fingers' middle", Near(at[2], mid, 1e-5f) && tsv::nativesword::Rigid(pose));
    tsv::nativedraw::ToModel(up, pose, at);
    Check("grips: forward, its blade along the grip", Near(at[2], mid + 50.0f, 1e-4f));
    GripPoseOf(true, 0.0f, 0.0f, pose);
    tsv::nativedraw::ToModel(up, pose, at);
    Check("grips: reverse, its blade the other way", tsv::nativesword::Rigid(pose) && Near(at[2], mid - 50.0f, 1e-4f));
    const float slid[3] = {0, 0, 4};
    GripPoseOf(false, 0.0f, 4.0f, pose);
    tsv::nativedraw::ToModel(slid, pose, at);
    Check("grips: slide 4, the hand 4 cm up its handle", Near(at[2], mid, 1e-5f));
    GripPoseOf(true, 0.0f, 4.0f, pose);
    tsv::nativedraw::ToModel(slid, pose, at);
    Check("grips: slide in reverse too", Near(at[2], mid, 1e-5f));
    GripPoseOf(false, 90.0f, 0.0f, pose);
    Check("grips: turned 90 degrees round its blade",
          tsv::nativesword::Rigid(pose) && Near(pose[1], 1.0f, 1e-5f) && Near(pose[10], 1.0f, 1e-6f));
    // Right-handed in every way.
    bool handed = true;
    for (int r = 0; r < 2; ++r) {
        for (float turn : {0.0f, 37.0f, -120.0f}) {
            GripPoseOf(r == 1, turn, 2.0f, pose);
            const float cz = pose[0] * pose[5] - pose[1] * pose[4];
            handed = handed && Near(cz, pose[10], 1e-5f);
        }
    }
    Check("grips: X x Y = Z", handed);

    const Foreign f = Make(8, -22.0f, 85.0f, 15.0f, 1.0f);
    float worst = 0.0f;
    for (int side = 0; side < 2; ++side) {
        for (int g = 0; g < 2; ++g) {
            float hand[16], frame[16], back[16];
            Frame(0.3f + side, -0.7f + g, 10.0f, -20.0f, 120.0f, hand);
            const Grip grip = g ? Grip::Reverse : Grip::Forward;
            if (!tsv::weapon::FrameFromHand(f.def, side, grip, 0.0f, hand, frame) ||
                !tsv::weapon::HandOnWeapon(f.def, side, grip, 0.0f, frame, back)) {
                worst = 1e9f;
                continue;
            }
            for (int i = 0; i < 16; ++i) worst = std::fmax(worst, std::fabs(back[i] - hand[i]));
        }
    }
    Check("grips: FrameFromHand and HandOnWeapon round trip, both hands, both grips", worst < 1e-3f);
    // The one rule: the grip frame's Z along its blade.
    Check("grips: along its blade: forward",
          tsv::weapon::DecideGrip(f.def, 0.9f, true, Grip::Reverse) == Grip::Forward);
    Check("grips: against it: reverse", tsv::weapon::DecideGrip(f.def, -0.9f, true, Grip::Forward) == Grip::Reverse);
    Check("grips: a pull from afar keeps the last grip",
          tsv::weapon::DecideGrip(f.def, 0.9f, false, Grip::Reverse) == Grip::Reverse);
}

void TestHolder() {
    Holder h;
    Check("holder: idle", h.phase() == Phase::Idle && !h.Busy(0) && !h.Busy(1));
    Check("holder: asked", h.Ask(0x1000, 1, Grip::Forward, 120.0f) && h.phase() == Phase::Asked && h.Busy(1) &&
                               !h.Busy(0) && !h.touched());
    Check("holder: one at a time", !h.Ask(0x2000, 0, Grip::Forward, 10.0f) && h.weapon() == 0x1000);
    Check("holder: taken: coming", h.Taken() && h.phase() == Phase::Coming && h.touched() && h.Holding());
    Check("holder: arrived: held", h.Arrived() && h.phase() == Phase::Held && h.Busy(1));
    Check("holder: not arrived twice", !h.Arrived());
    Check("holder: let go", h.Let() && h.phase() == Phase::Letting && !h.Busy(1) && h.touched());
    h.Released();
    Check("holder: released", h.phase() == Phase::Idle && h.weapon() == 0 && !h.touched());

    Holder r;
    r.Ask(0x1000, 0, Grip::Reverse, 30.0f);
    r.Refused();
    Check("holder: refused: nothing touched, idle", r.phase() == Phase::Idle && !r.touched());

    Holder early;
    early.Ask(0x1000, 0, Grip::Forward, 30.0f);
    Check("holder: let go before the take", early.Let() && early.phase() == Phase::Letting && !early.touched());
    Check("holder: the take comes after: undone at once", early.Taken() && early.touched() &&
                                                            early.phase() == Phase::Letting);
    early.Released();
    Check("holder: then released", early.phase() == Phase::Idle);

    Holder never;
    never.Ask(0x1000, 0, Grip::Forward, 30.0f);
    never.Let();
    never.Refused();
    Check("holder: let go, then the take refused: idle", never.phase() == Phase::Idle);

    Holder gone;
    gone.Ask(0x1000, 1, Grip::Forward, 30.0f);
    gone.Taken();
    gone.Gone();
    Check("holder: gone mid-glide", gone.phase() == Phase::Idle && !gone.Busy(1));
    Check("holder: a let-go when idle does nothing", !gone.Let());
    Check("holder: bad asks", !gone.Ask(0, 1, Grip::Forward, 1.0f) && !gone.Ask(0x1, 2, Grip::Forward, 1.0f));
}

void TestRules() {
    HandsNow h;
    h.gripHeld[0] = h.gripHeld[1] = true;
    Check("rules: held while the grip is down", MustLetGo(h, 1) == nullptr && MustLetGo(h, 0) == nullptr);
    h.katanaHand = 1;
    Check("rules: the katana into its hand drops it", MustLetGo(h, 1) != nullptr && MustLetGo(h, 0) == nullptr);
    h.katanaHand = -1;
    h.tantoHand = 0;
    Check("rules: the tanto into its hand drops it", MustLetGo(h, 0) != nullptr && MustLetGo(h, 1) == nullptr);
    h.tantoHand = -1;
    h.gripHeld[1] = false;
    Check("rules: the grip up lets it go", std::strcmp(MustLetGo(h, 1), "the grip let go") == 0);
    HandsNow d;
    d.gripHeld[1] = true;
    d.dead = true;
    Check("rules: Jin's death", MustLetGo(d, 1) != nullptr);
    d.dead = false;
    d.riding = true;
    Check("rules: riding", MustLetGo(d, 1) != nullptr);
    Check("rules: no hand", MustLetGo(HandsNow{}, 3) != nullptr);
    Check("rules: the first blade alone", RoleOf(false, false) == Role::First);
    Check("rules: an enemy's blade in each hand: the right first, the left second",
          RoleOf(false, false, 1, true) == Role::First && RoleOf(false, false, 0, true) == Role::Second &&
              RoleOf(false, false, 0, false) == Role::First);
    Check("rules: the second beside the katana or the tanto",
          RoleOf(true, false) == Role::Second && RoleOf(false, true) == Role::Second);
}

void TestWrites() {
    float m[16];
    Frame(0.4f, 1.1f, 300.0f, -50.0f, 20.0f, m);
    float scaled[16];
    std::memcpy(scaled, m, sizeof(m));
    const float s[3] = {1.0f, 1.0f, 1.25f};
    for (int r = 0; r < 3; ++r) {
        for (int k = 0; k < 3; ++k) scaled[r * 4 + k] *= s[r];
    }
    scaled[3] = 0.5f;  // the game's last column is kept
    float lengths[3], unit[16], back[16];
    Check("writes: row lengths", RowLengths(scaled, lengths) && Near(lengths[2], 1.25f, 1e-5f) &&
                                     Near(lengths[0], 1.0f, 1e-5f));
    Check("writes: made unit", Unscaled(scaled, unit) && tsv::nativesword::Rigid(unit));
    float worst = 0.0f;
    for (int i = 0; i < 16; ++i) worst = std::fmax(worst, std::fabs(unit[i] - m[i]));
    Check("writes: the unit frame is the frame", worst < 1e-5f);
    Scaled(unit, lengths, scaled, back);
    worst = 0.0f;
    for (int i = 0; i < 16; ++i) worst = std::fmax(worst, std::fabs(back[i] - scaled[i]));
    Check("writes: scaled back as the game had it", worst < 1e-4f);
    float flat[16] = {};
    Check("writes: a flat matrix refused", !RowLengths(flat, lengths) && !Unscaled(flat, unit));
    float q[4];
    tsv::nativedraw::ToQuaternion(m, q);
    Check("writes: its quaternion as read", QuaternionWay(q, m) == 1);
    const float conj[4] = {-q[0], -q[1], -q[2], q[3]};
    Check("writes: its conjugate", QuaternionWay(conj, m) == -1);
    const float neg[4] = {-q[0], -q[1], -q[2], -q[3]};
    Check("writes: the same turn negated", QuaternionWay(neg, m) == 1);
    const float other[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    Check("writes: another turn: not written", QuaternionWay(other, m) == 0);
    float out[4];
    QuaternionFor(-1, m, out);
    Check("writes: written in its way", Near(out[0], -q[0], 1e-5f) && Near(out[3], q[3], 1e-5f));
}

// Bout 240: the follow test. A write the game took (its transform number moved, +0x150 there
// after) and nothing moving it between: it follows. The first build's raw +0x150 write moved
// no number: that is "not taken", whatever +0x150 read.
void TestFollow() {
    Follow f;
    Check("follow: nothing yet", !f.Follows() && std::strcmp(f.Verdict(), "nothing written yet") == 0);
    for (int i = 0; i < 120; ++i) {
        f.Wrote(0.01f, true);
        f.Kept(0.0f);
    }
    Check("follow: every write taken, it follows", f.Follows() && f.writes == 120 && f.stamped == 120 &&
                                                     f.landed == 120);
    Follow raw;
    for (int i = 0; i < 10; ++i) raw.Wrote(0.0f, false);
    Check("follow: +0x150 written but the number never moved: not taken", !raw.Follows() &&
              std::strstr(raw.Verdict(), "transform number") != nullptr);
    Follow off = f;
    off.Wrote(12.0f, true);
    Check("follow: +0x150 elsewhere after the write", !off.Follows() &&
              std::strstr(off.Verdict(), "did NOT come") != nullptr && Near(off.worstAfter, 12.0f, 1e-6f));
    Follow moved = f;
    moved.Kept(30.0f);
    Check("follow: moved between the writes (the physics)", !moved.Follows() &&
              std::strstr(moved.Verdict(), "between") != nullptr);
    Follow nan;
    nan.Wrote(NAN, true);
    Check("follow: an unreadable place is not a landing", !nan.Follows() && nan.landed == 0);
    Follow cleared = moved;
    cleared.Clear();
    Check("follow: cleared at a new take", cleared.writes == 0 && cleared.worstBetween == 0.0f);
    const float a[3] = {1.0f, 2.0f, 3.0f}, b[3] = {4.0f, 6.0f, 3.0f};
    Check("follow: distance", Near(Distance3(a, b), 5.0f, 1e-6f));
    Check("follow: the game's TransformChanged slot and stamp", kTransformChangedSlot == 0x160 &&
              kTransformChanged == 0x5930B0 && kTransformStamp == 0x1D4 && kWorldFlags == 0xE2 && kInWorld == 4);
}

void TestCome() {
    Check("come: a snap at the hand", Near(ComeSeconds(0.0f, 290.0f), tsv::weapon::kSnapLeast, 1e-6f));
    Check("come: a snap at 45 cm", Near(ComeSeconds(45.0f, 290.0f), tsv::weapon::kSnapMost, 1e-6f));
    Check("come: the pull from 120 cm", Near(ComeSeconds(120.0f, 300.0f), 0.4f, 1e-5f));
    Check("come: as long from 200 as from 170", Near(ComeSeconds(200.0f, 340.0f), 0.5f, 1e-5f));
    Check("come: a bad speed is the katana's", Near(ComeSeconds(100.0f, NAN), 100.0f / 290.0f, 1e-5f));
}

}  // namespace

void TestHeldForEveryGate() {
    namespace hh = tsv::handtohand;
    for (int side = 0; side < 2; ++side) {
        for (const Phase p : {Phase::Asked, Phase::Coming, Phase::Held}) {
            const InHand mine = InHandOf(p, side, side);
            const InHand other = InHandOf(p, side, 1 - side);
            Check("gates: the taking hand has it", mine.any() && !other.any());
            // The fingers / the fist gate (CameraProbe.cpp: holds[] and HandHolds as the katana).
            tsv::unarmed::HandHolds u;
            u.weapon = mine.held;
            u.pulled = mine.coming;
            Check("gates: the fist gate sees a hand that holds something", !tsv::unarmed::Empty(u));
            const hh::Settings settings;
            Check("gates: its grip and trigger never make a free fist",
                  !hh::SuppressGrab(settings, tsv::unarmed::Empty(u), true, 1.0f) &&
                      !hh::MayPunch(settings, tsv::unarmed::Empty(u), true));
            hh::Gate gate;
            const float grip[2] = {1.0f, 1.0f}, trigger[2] = {1.0f, 1.0f};
            bool empty[2] = {true, true};
            empty[side] = tsv::unarmed::Empty(u);
            const hh::Output out = gate.Update(grip, trigger, empty, true, 1000, settings);
            Check("gates: the gate never suppresses its grip", !out.suppress[side] && !out.punch[side]);
            Check("gates: the other, empty hand is still a free fist", out.punch[1 - side]);
            // The pull: the hand is busy (ForcePull.h HandHolds.weapon).
            tsv::weapon::HandHolds w;
            w.weapon = mine.any();
            Check("gates: the pull's hand is busy", tsv::weapon::Busy(w));
        }
        Check("gates: nothing taken: nothing in either hand",
              !InHandOf(Phase::Idle, side, side).any() && !InHandOf(Phase::Letting, side, side).any());
    }
    Check("gates: no hand", !InHandOf(Phase::Held, -1, -1).any() && !InHandOf(Phase::Held, 2, 2).any());
}

void TestGripHold() {
    GripHold g;
    // Held for 300 images with the grip down: never let go, known or not.
    bool ever = false;
    for (int i = 0; i < 300; ++i) {
        ever = ever || g.Update(1, true, i % 7 != 0, 10u * i);
    }
    Check("grip hold: no release while the grip is held", !ever);
    // The grip up while the hand is lost: kept (the katana's "never a hand that was lost").
    Check("grip hold: up with the hand lost: kept", !g.Update(1, false, false, 3000));
    Check("grip hold: still up, the hand back: kept (no release seen)", !g.Update(1, false, true, 3010));
    Check("grip hold: pressed again", !g.Update(1, true, true, 3020));
    Check("grip hold: released with the hand known: let go", g.Update(1, false, true, 3030) && !g.watchdog());
    Check("grip hold: stays let go while up", g.Update(1, false, false, 3040));
    Check("grip hold: pressed again: held", !g.Update(1, true, true, 3050));
    // A new take starts held (its press had the grip down), whatever the last take did.
    Check("grip hold: a new take, the grip down", !g.Update(2, true, true, 3060));
    // The watchdog (2026-12-17): a release missed while the hand was lost; the hand back and its
    // grip open for more than kOpenMs lets go, said once.
    Check("grip hold: released while lost: kept", !g.Update(2, false, false, 3070));
    Check("grip hold: back and open: kept at first", !g.Update(2, false, true, 4000));
    Check("grip hold: open for kOpenMs: kept yet", !g.Update(2, false, true, 4000 + kOpenMs) && !g.watchdog());
    Check("grip hold: the watchdog lets go", g.Update(2, false, true, 4011 + kOpenMs) && g.watchdog());
    Check("grip hold: once", g.Update(2, false, true, 4022 + kOpenMs) && !g.watchdog());
    GripHold tap;
    Check("grip hold: a tap's press", !tap.Update(5, true, true, 0));
    Check("grip hold: the tap's release lets go, as the katana's", tap.Update(5, false, true, 170));
    // MustLetGo reads it as the grip.
    HandsNow h;
    h.gripHeld[0] = h.gripHeld[1] = true;
    Check("grip hold: held for MustLetGo", MustLetGo(h, 0) == nullptr && MustLetGo(h, 1) == nullptr);
}

// 2026-12-10: every class a row of the weapon system: both grips, anchors from the def, the take's
// place on the handle, and the last grip a pull falls back on.
void TestInherits() {
    for (const ClassSpec& c : kClasses) {
        if (IsLong(c.type) || IsShield(c.type)) {
            continue;  // TestPoles, TestBruteGear
        }
        const float high = c.minLength > 0.0f ? c.minLength : 86.0f;  // a box its row is for
        const Foreign f = Make(c.type, -20.0f, high);
        Check("inherit: every row makes a def", f.ok && std::strcmp(f.def.name, c.name) == 0);
        Check("inherit: its two-hand trait", f.def.steersWithBoth == c.twoHand);
        Check("inherit: both grips allowed", f.def.grips[0].allowed && f.def.grips[1].allowed);
        Check("inherit: an anchor from its handle", f.def.anchorCount == 1 &&
                                                     Near(f.def.anchors[0].from, f.def.spec.pommel, 1e-4f) &&
                                                     Near(f.def.anchors[0].to, f.def.spec.guard, 1e-4f));
        float why = 0.0f;
        (void)why;
        tsv::weapon::GripWhy w;
        Check("inherit: thumb to the guard, met: forward",
              tsv::weapon::DecideGrip(f.def, 0.9f, true, Grip::Reverse, &w) == Grip::Forward);
        Check("inherit: thumb to the pommel, met: reverse",
              tsv::weapon::DecideGrip(f.def, -0.9f, true, Grip::Forward, &w) == Grip::Reverse);
        Check("inherit: a pull from afar keeps the last grip, reverse",
              tsv::weapon::DecideGrip(f.def, 0.9f, false, Grip::Reverse, &w) == Grip::Reverse &&
                  w == tsv::weapon::GripWhy::NotMet);
    }
    Check("inherit: the table names the takeable classes", Takeable(7) && Takeable(8) && Takeable(9) &&
                                                             Takeable(49) && Takeable(15) && Takeable(33) &&
                                                             Takeable(50) && Takeable(18) && !Takeable(10) &&
                                                             !Takeable(29));
    // The anchor: a palm on the handle closes there; off the guard end it is kept under the guard.
    const Foreign f = Make(8, -22.0f, 85.0f);
    const float onHandle[3] = {1.0f, 0.0f, -6.0f};
    const tsv::weapon::AnchorPick a = tsv::weapon::PickAnchor(f.def, onHandle);
    Check("anchor: the palm on the handle: met, where it closed", a.index == 0 && a.met && Near(a.along, -6.0f, 1e-4f));
    const float nearGuard[3] = {0.0f, 0.0f, 7.5f};
    const tsv::weapon::AnchorPick g = tsv::weapon::PickAnchor(f.def, nearGuard);
    Check("anchor: kept a whole fist under the guard",
          g.met && Near(g.along, f.def.spec.guard - tsv::weapon::kFistHalf - tsv::weapon::kAnchorGuardRoom, 1e-3f));
    const float far[3] = {80.0f, 0.0f, 30.0f};
    const tsv::weapon::AnchorPick p = tsv::weapon::PickAnchor(f.def, far);
    Check("anchor: a hand far off never met it: the authored place", !p.met && Near(p.along, 0.0f, 1e-4f));
    Check("anchor: no palm: the authored place", Near(tsv::weapon::PickAnchor(f.def, nullptr).along, 0.0f, 1e-4f));
    // Held where the anchor said: the fingers' middle at `holdAt` (the grip pose's slide).
    const Foreign held = Make(8, -22.0f, 85.0f, 0.0f, 0.0f, 0.0f, -6.0f);
    Check("anchor: held at the anchor", Near(held.def.spec.hand, -6.0f, 1e-4f) &&
                                            Near(held.def.anchors[0].at, 0.0f, 1e-4f));
    float poseAt[16];
    GripPoseOf(false, 0.0f, -6.0f, poseAt);
    Check("anchor: the forward pose slid", Near(held.def.grips[0].pose[14], poseAt[14], 1e-4f));
    // The last grip: the weapon's own, else the hand's, else the class default.
    using tsv::weapon::LastGripFor;
    Check("last: the weapon's own", LastGripFor(true, Grip::Reverse, true, Grip::Forward, Grip::Forward) == Grip::Reverse);
    Check("last: never taken: the hand's", LastGripFor(false, Grip::Forward, true, Grip::Reverse, Grip::Forward) == Grip::Reverse);
    Check("last: nothing known: the default", LastGripFor(false, Grip::Reverse, false, Grip::Reverse, Grip::Forward) == Grip::Forward);
    tsv::weapon::LentGrips lent;
    Grip out = Grip::Forward;
    Check("lent: unknown at first", !lent.Find(0x1234, &out));
    lent.Note(0x1234, Grip::Reverse);
    Check("lent: kept", lent.Find(0x1234, &out) && out == Grip::Reverse);
    for (uintptr_t i = 1; i <= 8; ++i) {
        lent.Note(0x9000 + i, Grip::Forward);
    }
    Check("lent: the oldest goes", !lent.Find(0x1234, &out));
}

// docs/MORE-WEAPONS.md P1: the poles, through the same weapon system.
void TestPoles() {
    using tsv::enemyweapons::ParseSwitch;
    Check("poles: on with take", ParseSwitch(true, "take").poles);
    Check("poles: nopoles keeps to swords",
          ParseSwitch(true, "take nopoles").take && !ParseSwitch(true, "take nopoles").poles);
    Check("poles: the word alone takes", ParseSwitch(true, "poles").take && ParseSwitch(true, "poles").poles);
    Check("poles: none without take", !ParseSwitch(true, "pull").poles && !ParseSwitch(false, "take").poles);
    char text[400];
    Check("poles: described", tsv::enemyweapons::DescribeSwitch(ParseSwitch(true, "take"), text, sizeof(text)) > 0 &&
                                  std::strstr(text, "pole") != nullptr);
    // Every pole row, on the boxes seen (research 1.2): the origin near the middle or the butt.
    const float boxes[][2] = {{-115.0f, 140.0f}, {-126.0f, 142.0f}, {-22.0f, 165.0f}, {-130.0f, 138.0f}};
    int poles = 0;
    for (const ClassSpec& c : kClasses) {
        if (!IsPole(c.type)) {
            continue;
        }
        ++poles;
        for (const auto& b : boxes) {
            const Foreign f = Make(c.type, b[0], b[1]);
            const auto& d = f.def;
            Check("poles: a def", f.ok && f.pole && std::strcmp(d.name, c.name) == 0);
            Check("poles: both hands steer, a head", d.steersWithBoth && std::isfinite(d.headFrom) &&
                                                         d.headFrom < b[1] && d.headFrom >= b[1] - c.head - 1e-3f);
            Check("poles: its haft is the handle, butt to head",
                  Near(d.handle.from, b[0] + kButtRoom, 1e-4f) && Near(d.handle.to, d.headFrom, 1e-4f));
            Check("poles: one long anchor along the haft",
                  d.anchorCount == 1 && Near(d.anchors[0].from, d.handle.from, 1e-4f) &&
                      Near(d.anchors[0].to, d.handle.to, 1e-4f) && d.anchors[0].to - d.anchors[0].from > 100.0f);
            Check("poles: held at the origin (the enemy's fist), on the haft",
                  Near(d.spec.hand, 0.0f, 1e-4f) && Near(d.anchors[0].at, 0.0f, 1e-4f));
            Check("poles: forward grip only",
                  d.grips[0].allowed && !d.grips[1].allowed &&
                      tsv::weapon::DecideGrip(d, -0.9f, true, Grip::Reverse) == Grip::Forward);
            Check("poles: its meet reach and weight",
                  d.meetReach == kPoleMeetReach && d.spec.mass == c.mass && d.spec.mass > 1.0f);
            float last = -1e9f;
            bool rising = true;
            for (int i = 0; i < tsv::swing::kPoints; ++i) {
                const float z = SwingZ(f, i);
                rising = rising && z > last;
                last = z;
            }
            Check("poles: the swing points rise from the butt to the tip (P1b: the whole haft hits and blocks)",
                  rising && Near(SwingZ(f, 0), b[0] + kButtPoint, 1e-4f) && Near(last, b[1], 1e-4f) &&
                      SwingZ(f, 0) < d.spec.hand);
            const Shares s = SharesOf(f);
            int head = 0;
            for (int i = 0; i < tsv::swing::kPoints; ++i) {
                head += !s.blunt[i] ? 1 : 0;
            }
            Check("poles: the head has four swing points, the tip one of them",
                  head == tsv::swing::kPoints - kHaftPoints && !s.blunt[tsv::swing::kPoints - 1]);
            Check("poles: the tip's thrust is the point's, its cut the head's",
                  s.on && Near(s.thrust[tsv::swing::kPoints - 1], c.thrust, 1e-6f) &&
                      Near(s.cut[tsv::swing::kPoints - 1], c.damage, 1e-6f));
            Check("poles: the haft shoves at 0.4, a thrust or not",
                  s.blunt[0] && Near(s.cut[0], kHaftShare, 1e-6f) && Near(s.thrust[0], kHaftShare, 1e-6f));
            Check("poles: zones", ZoneOf(f, 0, true) == Zone::Haft &&
                                      ZoneOf(f, tsv::swing::kPoints - 1, true) == Zone::Point &&
                                      ZoneOf(f, tsv::swing::kPoints - 1, false) == Zone::Head);
        }
        // Met on the haft: held where the hand closed; near the head: kept on the haft.
        const Foreign at = Make(c.type, -115.0f, 140.0f, 0.0f, 0.0f, 0.0f, 60.0f);
        Check("poles: held where it closed", Near(at.def.spec.hand, 60.0f, 1e-4f));
        const Foreign past = Make(c.type, -115.0f, 140.0f, 0.0f, 0.0f, 0.0f, 139.0f);
        Check("poles: never held on the head",
              past.ok && past.def.spec.hand <= past.def.headFrom - 0.5f * tsv::weapon::kFist + 1e-4f);
        const float lowPalm[3] = {1.0f, 0.0f, -80.0f};
        const tsv::weapon::AnchorPick pick = tsv::weapon::PickAnchor(at.def, lowPalm);
        Check("poles: a palm far down the haft met it there",
              pick.index == 0 && pick.met && Near(pick.along, -80.0f, 1e-3f));
        // enemy_weapons.txt `damage` scales every zone alike.
        const Foreign scaled = Make(c.type, -115.0f, 140.0f, 0.0f, 0.0f, 2.0f * c.damage);
        Check("poles: damage scales every zone", Near(scaled.damage, 2.0f * c.damage, 1e-5f) &&
                                                   Near(scaled.thrust, 2.0f * c.thrust, 1e-5f) &&
                                                   Near(scaled.haft, 2.0f * kHaftShare, 1e-5f));
    }
    Check("poles: six rows (spear, halberd, pike, glaive, bladed staff, fire lance)", poles == 6);
    Check("poles: a box too short is not a pole's", !Make(15, -40.0f, 60.0f).ok);
    Check("poles: a NaN box", !Make(16, NAN, 140.0f).ok);
    // Swords unchanged by the trait.
    const Foreign k = Make(8, -22.0f, 85.0f);
    const Shares ks = SharesOf(k);
    Check("poles: a sword does not steer with both, no zones",
          !k.def.steersWithBoth && !std::isfinite(k.def.headFrom) && !k.pole && !ks.on &&
              ZoneOf(k, 0, true) == Zone::Blade);
    Check("poles: nor the katana", !tsv::weapon::KatanaDef().steersWithBoth);
    // The highlight: a pole along its haft, a sword round its handle.
    float lit[2];
    LitRange(16, -126.0f, 142.0f, lit);
    Check("poles: lit along the haft", Near(lit[0], -116.0f, 1e-4f) && Near(lit[1], 142.0f, 1e-4f));
    LitRange(8, -22.0f, 85.0f, lit);
    Check("poles: a sword lit as before", Near(lit[0], -22.0f, 1e-4f) && Near(lit[1], kGuardAbove + 4.0f, 1e-4f));
}

// P1b: which end is the head (`pole_head low`), and what the collision layer needs of a pole.
void TestStops() {
    using tsv::enemyweapons::ParseSwitch;
    Check("p1b: pole_head high by default", !ParseSwitch(true, "take").poleHeadLow);
    Check("p1b: pole_head low", ParseSwitch(true, "take pole_head low").poleHeadLow &&
                                    ParseSwitch(true, "take pole_head low").poles);
    Check("p1b: pole_head high", !ParseSwitch(true, "take pole_head high").poleHeadLow);
    Check("p1b: pole_head with no value leaves the next word", !ParseSwitch(true, "take pole_head nopoles").poles &&
                                                                  !ParseSwitch(true, "take pole_head nopoles").poleHeadLow);
    // A flipped halberd: the def runs the other way, its head at the game's low end.
    const Foreign up = Make(16, -115.0f, 140.0f);
    const Foreign down = Make(16, -115.0f, 140.0f, 0.0f, 0.0f, 0.0f, NAN, true);
    Check("p1b: not flipped by default", up.ok && !up.flipped);
    Check("p1b: flipped: its def's box mirrored", down.ok && down.flipped && Near(down.low, -140.0f, 1e-4f) &&
                                                     Near(down.high, 115.0f, 1e-4f));
    Check("p1b: flipped: its head at the game's low end",
          Near(down.def.headFrom, 115.0f - 45.0f, 1e-3f) && Near(down.def.spec.tip, 115.0f, 1e-4f));
    Check("p1b: a sword is never flipped", !Make(8, -22.0f, 85.0f, 0.0f, 0.0f, 0.0f, NAN, true).flipped);
    // The flip is its own inverse, rigid, and keeps the place.
    float g[16], d[16], back[16];
    Frame(0.4f, 0.9f, 10.0f, -20.0f, 30.0f, g);
    FlipFrame(true, g, d);
    FlipFrame(true, d, back);
    bool same = true;
    for (int i = 0; i < 16; ++i) same = same && Near(back[i], g[i], 1e-6f);
    Check("p1b: flip twice is none", same);
    Check("p1b: flip is rigid, the place kept",
          tsv::nativesword::Rigid(d) && d[12] == g[12] && d[13] == g[13] && d[14] == g[14]);
    // A point at the def's head is at the game's low end: the same place in the world.
    const float headDef[3] = {0.0f, 0.0f, 100.0f};
    float headGame[3], a[3], b[3];
    FlipPoint(true, headDef, headGame);
    tsv::nativedraw::ToModel(headDef, d, a);
    tsv::nativedraw::ToModel(headGame, g, b);
    Check("p1b: the def's point and the game's are one place", Near(a[0], b[0], 1e-3f) && Near(a[1], b[1], 1e-3f) &&
                                                                   Near(a[2], b[2], 1e-3f) && headGame[2] == -100.0f);
    FlipFrame(false, g, d);
    same = true;
    for (int i = 0; i < 16; ++i) same = same && d[i] == g[i];
    Check("p1b: not flipped: a copy", same);
    float lit[2];
    LitRange(16, -115.0f, 140.0f, lit, true);
    Check("p1b: lit from the low end, flipped", Near(lit[0], -115.0f, 1e-4f) && Near(lit[1], 130.0f, 1e-4f));
    // Its body shape: a pole's whole length, the haft thin; a sword's as the katana's.
    const tsv::swordbody::Shape ps = BodyShapeOf(up);
    Check("p1b: a pole's body shape runs butt to tip",
          Near(ps.local[0][2], up.def.spec.pommel, 1e-4f) &&
              Near(ps.local[tsv::swordbody::kSamples - 1][2], up.def.spec.tip, 1e-4f) &&
              Near(ps.radius[0], kHaftRadius, 1e-6f) && Near(ps.hand[2], up.def.spec.hand, 1e-4f));
    Check("p1b: it lets through only further, by its length", ps.most > 3.0f * tsv::swordbody::kMost);
    const Foreign sword = Make(8, -22.0f, 85.0f);
    const tsv::swordbody::Shape ss = BodyShapeOf(sword);
    const tsv::swordbody::Shape ks = tsv::heldblade::BodyShape(sword.def.spec);
    Check("p1b: a sword's body shape as before",
          Near(ss.local[0][2], ks.local[0][2], 1e-6f) && Near(ss.most, ks.most, 1e-6f));
    // The stops' change: from before to after, applied to the same frame gives after; a hand
    // moved by it keeps its place on the weapon.
    float before[16], after[16], delta[16], again[16];
    Frame(0.3f, -0.6f, 5.0f, 7.0f, 100.0f, before);
    Frame(0.5f, -0.4f, 12.0f, 3.0f, 96.0f, after);
    Check("p1b: a change", RigidDelta(before, after, delta));
    tsv::nativedraw::Compose(before, delta, again);
    same = true;
    for (int i = 0; i < 16; ++i) same = same && Near(again[i], after[i], 1e-4f);
    Check("p1b: the change brings before to after", same);
    float wrist[3] = {1.0f, 2.0f, 3.0f}, fingers[3] = {0.0f, 0.0f, 1.0f}, thumb[3] = {1.0f, 0.0f, 0.0f};
    float onBefore[3];
    tsv::nativedraw::ToLocal(wrist, before, onBefore);
    MoveByDelta(delta, wrist, fingers, thumb);
    float onAfter[3];
    tsv::nativedraw::ToLocal(wrist, after, onAfter);
    Check("p1b: the support hand stays where it holds", Near(onBefore[0], onAfter[0], 1e-3f) &&
                                                          Near(onBefore[1], onAfter[1], 1e-3f) &&
                                                          Near(onBefore[2], onAfter[2], 1e-3f));
    Check("p1b: its ways stay unit", Near(std::hypot(fingers[0], fingers[1], fingers[2]), 1.0f, 1e-4f));
    const float bent[16] = {1, 0, 0, 0, 0, 2, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    Check("p1b: not rigid, no change", !RigidDelta(before, bent, delta));
    // A correction moves the frame as it moves the player's weapon's points.
    tsv::bladetouch::Correction c;
    c.turn[2] = 0.3f;
    c.move[0] = 4.0f;
    const float pivot[3] = {5.0f, 7.0f, 100.0f};
    float moved[16];
    Corrected(c, pivot, before, moved);
    const float tipLocal[3] = {0.0f, 0.0f, 140.0f};
    float tip[3], tipMoved[3], tipPlaced[3];
    tsv::nativedraw::ToModel(tipLocal, before, tip);
    tsv::nativedraw::ToModel(tipLocal, moved, tipMoved);
    tsv::bladetouch::Place(c, pivot, tip, tipPlaced);
    Check("p1b: corrected as the points are", tsv::nativesword::Rigid(moved) && Near(tipMoved[0], tipPlaced[0], 1e-3f) &&
                                                Near(tipMoved[1], tipPlaced[1], 1e-3f) &&
                                                Near(tipMoved[2], tipPlaced[2], 1e-3f));
    tsv::bladetouch::Correction none;
    Corrected(none, pivot, before, moved);
    same = true;
    for (int i = 0; i < 16; ++i) same = same && Near(moved[i], before[i], 1e-5f);
    Check("p1b: no correction, no change", same);
}

// 2026-12-12, the owner by two dead Heavy Shieldmen: "I should be able to pick up and use brute
// shield and weapons". The heavies are held as poles are, heavier, the mace blunt; the shields
// are taken into a hand and guard that side (ShieldGuard.h).
void TestBruteGear() {
    using tsv::enemyweapons::ParseSwitch;
    // The heavies: rows, held as a pole (two hands steer), heavier than any pole.
    float heaviestPole = 0.0f;
    for (const ClassSpec& c : kClasses) {
        if (IsPole(c.type)) heaviestPole = std::fmax(heaviestPole, c.mass);
    }
    const Foreign mace = Make(33, -30.0f, 153.0f);  // 183 cm, as seen (research 1.2)
    Check("heavy: a mace", mace.ok && mace.pole && mace.heavy && mace.blunt && !mace.shield);
    Check("heavy: both hands steer it, a head at its high end",
          mace.def.steersWithBoth && std::isfinite(mace.def.headFrom) && mace.def.headFrom < 153.0f);
    Check("heavy: heavier than every pole", mace.def.spec.mass > heaviestPole && mace.def.spec.mass >= 2.0f);
    Check("heavy: hits harder than the katana", mace.damage > 1.0f);
    Check("heavy: held at the origin (the brute's fist)", Near(mace.def.spec.hand, 0.0f, 1e-4f));
    const Foreign axe = Make(50, -20.0f, 90.0f);  // a short one: allowed for a heavy
    Check("heavy: a short heavy axe", axe.ok && axe.heavy && !axe.blunt && axe.def.steersWithBoth);
    Check("heavy: an axe too short", !Make(50, -10.0f, 30.0f).ok);
    Check("heavy: a pole as short is not a pole", !Make(16, -20.0f, 90.0f).ok);
    Check("heavy: its class", std::strcmp(mace.def.cls.name, kHeavyClass.name) == 0);
    // The mace's hits are blows: no edge on any point.
    const Shares ms = SharesOf(mace);
    bool allBlunt = ms.on && ms.blow;
    for (int i = 0; i < tsv::swing::kPoints; ++i) allBlunt = allBlunt && ms.blunt[i];
    Check("heavy: the mace is blunt all along", allBlunt);
    const Shares as = SharesOf(axe);
    Check("heavy: the axe's head cuts", as.on && !as.blow && !as.blunt[tsv::swing::kPoints - 1] &&
                                            Near(as.cut[tsv::swing::kPoints - 1], axe.damage, 1e-5f));
    Check("heavy: the haft of the axe shoves", as.blunt[0] && Near(as.cut[0], axe.haft, 1e-5f));
    // The shields.
    const Foreign tall = Make(18, -41.0f, 42.0f);  // bout 308: box -41..42, 83 cm
    Check("shield: the tall shield", tall.ok && tall.shield && !tall.pole && tall.damage == 0.0f);
    Check("shield: one grip, forward", tall.def.grips[0].allowed && !tall.def.grips[1].allowed &&
                                           tall.def.defaultGrip == Grip::Forward);
    Check("shield: held at its middle", Near(tall.def.spec.hand, 0.0f, 1e-4f) && tall.def.anchorCount == 1 &&
                                            tall.def.anchors[0].from < 0.0f && tall.def.anchors[0].to > 0.0f);
    Check("shield: never steered by both", !tall.def.steersWithBoth);
    Check("shield: a weight", tall.def.spec.mass > 1.5f && Make(56, -17.0f, 17.0f).def.spec.mass < 1.0f);
    Check("shield: its guard's radius", Near(tall.radius, 27.0f, 1e-4f));
    Check("shield: a round one", Make(17, -31.0f, 31.0f).ok && Make(56, -17.0f, 17.0f).ok);
    Check("shield: its middle must be in its box", !Make(18, 5.0f, 90.0f).ok);
    Check("shield: too long a box", !Make(17, -100.0f, 100.0f).ok);
    Check("shield: no real hits", !SharesOf(tall).on);
    float lit[2];
    LitRange(18, -41.0f, 42.0f, lit);
    Check("shield: lit all over", Near(lit[0], -41.0f, 1e-4f) && Near(lit[1], 42.0f, 1e-4f));
    // The switch.
    const auto all = ParseSwitch(true, "take");
    Check("gate: take takes them all", Takeable(33, all) && Takeable(18, all) && Takeable(16, all) && Takeable(8, all));
    const auto noHeavy = ParseSwitch(true, "take noheavy");
    Check("gate: noheavy", !Takeable(33, noHeavy) && !Takeable(50, noHeavy) && Takeable(18, noHeavy) &&
                               NotTakenWhy(33, noHeavy) != nullptr && NotTakenWhy(18, noHeavy) == nullptr);
    const auto noShields = ParseSwitch(true, "take noshields");
    Check("gate: noshields", !Takeable(17, noShields) && Takeable(33, noShields) &&
                                 std::strstr(NotTakenWhy(56, noShields), "noshields") != nullptr);
    Check("gate: a bow never", !Takeable(10, all) && NotTakenWhy(10, all) != nullptr);
    Check("gate: the old two-word form keeps to swords and poles", Takeable(8, true) && Takeable(15, true) &&
                                                                       !Takeable(33, true) && !Takeable(18, true));
    // ShieldGuard.h: its capsule, its grade, its reach.
    using namespace tsv::shieldguard;
    float a[3], b[3];
    Check("guard: the tall shield's segment", Segment(-41.0f, 42.0f, 27.0f, a, b) && Near(a[2], -14.0f, 1e-4f) &&
                                                  Near(b[2], 15.0f, 1e-4f) && a[0] == 0.0f && b[1] == 0.0f);
    Check("guard: a round one is a ball at its middle",
          Segment(-31.0f, 31.0f, 31.0f, a, b) && Near(a[2], 0.0f, 1e-4f) && Near(b[2], 0.0f, 1e-4f));
    Check("guard: bad numbers", !Segment(NAN, 10.0f, 5.0f, a, b) && !Segment(10.0f, -10.0f, 5.0f, a, b) &&
                                    !Segment(-10.0f, 10.0f, 0.0f, a, b));
    using tsv::blade::Guard;
    Check("guard: a shield held still blocks under parries only",
          Grade(Guard::Block, true, 0.0f, 300.0f, true) == Guard::Block);
    Check("guard: a forearm held still does not", Grade(Guard::Block, false, 0.0f, 300.0f, true) == Guard::None);
    Check("guard: a shield's parry kept", Grade(Guard::Perfect, true, 900.0f, 300.0f, true) == Guard::Perfect);
    Check("guard: nothing met is nothing", Grade(Guard::None, true, 0.0f, 300.0f, true) == Guard::None);
    Check("guard: the shield's reach", Reach(true, 27.0f, 30.0f) == 27.0f && Reach(false, 27.0f, 30.0f) == 30.0f &&
                                           Reach(true, NAN, 30.0f) == 30.0f);
    Check("guard: a held shield always guards", Guards(true, false) && !Guards(false, false) && Guards(false, true));
}

// The hand a taken weapon is in reaches the body stop (2026-12-14: a saber in the left hand was
// stopped by its own left palm; the def's spec always said the right hand).
void TestHeldSide() {
    const Foreign s = Make(8, -22.0f, 85.0f);
    Check("held side: a def's spec says the right hand", s.ok && s.def.spec.side == 1);
    const tsv::heldblade::Spec left = HeldSpec(s.def.spec, 0, Grip::Forward);
    const tsv::heldblade::Spec right = HeldSpec(s.def.spec, 1, Grip::Reverse);
    Check("held side: in the left hand, forward", left.side == 0 && left.way == Grip::Forward);
    Check("held side: in the right hand, reverse", right.side == 1 && right.way == Grip::Reverse);
    const bool fresh[2] = {true, true};
    const tsv::weaponcollide::ArmStops l = tsv::weaponcollide::ArmStopsFor(left.side, false, -1, fresh);
    Check("held side: the left palm and forearm never stop a weapon the left hand holds",
          !l.forearm[0] && l.forearm[1] && l.upperArm[0] && l.upperArm[1]);
    // A shield (a face: as a reverse blade) in the left hand: its strap-side upper arm is no stop.
    const tsv::weaponcollide::ArmStops sh = tsv::weaponcollide::ArmStopsFor(left.side, true, -1, fresh);
    Check("held side: a shield in the left: its own upper arm free, the right one stops",
          !sh.upperArm[0] && sh.upperArm[1] && !sh.forearm[0] && sh.forearm[1]);
    Check("held side: the spec's shape is the same in either hand",
          left.pommel == s.def.spec.pommel && left.tip == s.def.spec.tip && right.tip == s.def.spec.tip);
}

// 2026-12-15, the owner: "big brute swords are grabbed upside down when they should be in forward
// grip. Reverse grip should be an option. And it was missing the 2-hand trait".
void TestTraitsAndGrip() {
    using tsv::enemyweapons::GripDefault;
    using tsv::enemyweapons::ParseSwitch;
    using tsv::weapon::GripWhy;
    // The words.
    Check("grip word: forward by default", ParseSwitch(true, "take").grip == GripDefault::Forward);
    Check("grip word: reverse", ParseSwitch(true, "take grip reverse").grip == GripDefault::Reverse);
    Check("grip word: auto", ParseSwitch(true, "take grip auto slide 2").grip == GripDefault::Auto &&
                                 ParseSwitch(true, "take grip auto slide 2").slide == 2.0f);
    Check("grip word: forward", ParseSwitch(true, "grip forward take").grip == GripDefault::Forward);
    Check("grip word: a bad value leaves the next word", ParseSwitch(true, "grip slide 3 take").slide == 3.0f &&
                                                             ParseSwitch(true, "grip slide 3 take").grip ==
                                                                 GripDefault::Forward);
    char text[600];
    Check("grip word: described", tsv::enemyweapons::DescribeSwitch(ParseSwitch(true, "take grip reverse"), text,
                                                                    sizeof(text)) > 0 &&
                                      std::strstr(text, "grip reverse") != nullptr);
    // The brutes' greatsword: type 49 at 135 cm (box -27..108, as logged 2026-12-14 15:09:40).
    const Foreign great = Make(49, -27.0f, 108.0f);
    Check("greatsword: its class", great.ok && std::strcmp(great.def.cls.name, kGreatswordClass.name) == 0 &&
                                       std::strcmp(great.def.name, "an enemy's greatsword") == 0);
    Check("greatsword: two-hand", great.def.steersWithBoth && ClassOf(49, 135.0f)->twoHand);
    Check("greatsword: heavier than the katana and the elite sword",
          great.def.spec.mass > Make(49, -14.0f, 77.0f).def.spec.mass && great.def.spec.mass > 1.5f);
    Check("greatsword: its long handle", Near(great.def.handle.from, -27.0f, 1e-4f) && great.def.handle.to > 0.0f);
    Check("greatsword: named by its length", std::strcmp(NameOf(49, 135.0f), "an enemy's greatsword") == 0 &&
                                                 std::strcmp(NameOf(49, 91.0f), "an enemy's elite sword") == 0 &&
                                                 std::strcmp(NameOf(49), "an enemy's elite sword") == 0);
    // The 91 cm elite sword (07:53:23's): two-hand too, its own class name.
    const Foreign elite = Make(49, -14.0f, 77.0f);
    Check("elite sword: two-hand, a sword's class", elite.ok && elite.def.steersWithBoth &&
                                                        std::strcmp(elite.def.cls.name, kForeignClass.name) == 0);
    // A saber: one hand.
    const Foreign saber = Make(9, -14.0f, 77.0f);
    Check("saber: one-hand", saber.ok && !saber.def.steersWithBoth);
    Check("katana: two-hand", Make(7, -20.0f, 86.0f).def.steersWithBoth);
    // The audit: every pole and heavy two-handed, every shield one-handed.
    for (const ClassSpec& c : kClasses) {
        if (IsLong(c.type)) Check("audit: a pole or heavy is two-handed", c.twoHand);
        if (IsShield(c.type)) Check("audit: a shield is one-handed", !c.twoHand);
    }
    // The grip: 07:53:23, a pull from 141 cm (never met) right after the tanto (reverse) in that
    // hand: forward now, by default.
    const TakeGrip pulled = ChooseGrip(great.def, GripDefault::Forward, -0.96f, false, false, Grip::Forward, true,
                                       Grip::Reverse);
    Check("grip: brute sword pulled after the tanto: forward", pulled.grip == Grip::Forward &&
                                                                   pulled.why == GripWhy::NotMet);
    const TakeGrip near = ChooseGrip(elite.def, GripDefault::Forward, 0.10f, true, false, Grip::Forward, true,
                                     Grip::Reverse);
    Check("grip: met across the handle: forward", near.grip == Grip::Forward && near.why == GripWhy::Across);
    const TakeGrip sab = ChooseGrip(saber.def, GripDefault::Forward, 0.9f, true, false, Grip::Forward, false,
                                    Grip::Forward);
    Check("grip: a saber, forward", sab.grip == Grip::Forward);
    // Reverse on request: the switch, or the grip snap (the hand clearly toward the pommel).
    Check("grip: grip reverse: a pull comes reverse",
          ChooseGrip(great.def, GripDefault::Reverse, 0.9f, false, false, Grip::Forward, false, Grip::Forward).grip ==
              Grip::Reverse);
    Check("grip: the snap still takes reverse",
          ChooseGrip(saber.def, GripDefault::Forward, -0.9f, true, false, Grip::Forward, true, Grip::Forward).grip ==
              Grip::Reverse);
    Check("grip: and forward under grip reverse",
          ChooseGrip(saber.def, GripDefault::Reverse, 0.9f, true, false, Grip::Reverse, true, Grip::Reverse).grip ==
              Grip::Forward);
    // This weapon's own last grip holds (the force pull keeps the last grip).
    Check("grip: a pull keeps this weapon's own last grip",
          ChooseGrip(saber.def, GripDefault::Forward, 0.9f, false, true, Grip::Reverse, true, Grip::Forward).grip ==
              Grip::Reverse);
    // grip auto: the old rule, the hand's last blade grip.
    Check("grip: auto falls back on the hand's",
          ChooseGrip(great.def, GripDefault::Auto, 0.9f, false, false, Grip::Forward, true, Grip::Reverse).grip ==
              Grip::Reverse);
    // A pole has one grip: forward whatever is asked.
    Check("grip: a pole forward under grip reverse",
          ChooseGrip(Make(16, -115.0f, 140.0f).def, GripDefault::Reverse, -0.9f, true, false, Grip::Reverse, true,
                     Grip::Reverse)
                  .grip == Grip::Forward);
    // The forward grip from its own axes: its +Z along the grip's (the blade up from the thumb).
    Check("grip: the forward pose keeps its +Z", Near(great.def.grips[0].pose[10], 1.0f, 1e-5f) &&
                                                     Near(great.def.grips[1].pose[10], -1.0f, 1e-5f));
    // The line.
    Check("traits: described", DescribeTraits(great, text, sizeof(text)) > 0 && std::strstr(text, "TWO-HAND") &&
                                   std::strstr(text, "greatsword"));
    Check("traits: one-hand saber", DescribeTraits(saber, text, sizeof(text)) > 0 && std::strstr(text, "one-hand"));
}

// 2026-12-15: the remaining enemy types (hook swords 44/45, the grenadier's dagger 46, the fire lance
// 47, the torch 54): a row each, its class, grip, hands, numbers and collision layer.
void TestRemainingRows() {
    namespace cl = tsv::collisionlayer;
    namespace wt = tsv::weapontypes;
    // Every enemy-held weapon type of the game's table now has a row (bows and thrown ammo aside).
    for (const wt::Row& r : wt::kTypes) {
        const bool held = r.enemy && r.kind != wt::Kind::Bow && r.kind != wt::Kind::Thrown;
        if (held) Check("remaining: every enemy-held weapon type has a row", Takeable(r.type));
    }
    // The hook swords: one-hand, saber-like, their own class, forward by default, steel.
    for (int type : {44, 45}) {
        const Foreign h = Make(type, -18.0f, 82.0f);
        Check("hook sword: taken, one-hand", h.ok && !h.def.steersWithBoth && !h.pole && !h.flipped);
        Check("hook sword: its class", std::strcmp(h.def.cls.name, kHookSwordClass.name) == 0 &&
                                           std::strcmp(h.def.name, "an enemy's hook sword") == 0);
        Check("hook sword: a saber's hit, a little heavier", Near(h.damage, 0.9f, 1e-6f) &&
                                                                 h.def.spec.mass > Make(8, -18.0f, 82.0f).def.spec.mass);
        Check("hook sword: forward by default, reverse allowed",
              h.def.defaultGrip == Grip::Forward && h.def.grips[0].allowed && h.def.grips[1].allowed);
        const cl::Collider c = cl::ColliderOf(h.def);
        Check("hook sword: a steel blade on the layer", c.build == cl::Build::Blade &&
                                                            c.material == cl::Material::Steel);
    }
    // The grenadier's dagger, as logged (box -37..10): its blade down from the fist, turned round.
    Check("dagger: BladeLow on its box, not on a saber's", BladeLow(-37.0f, 10.0f) && !BladeLow(-18.0f, 82.0f) &&
                                                             !BladeLow(-5.0f, 10.0f) && !BladeLow(NAN, 10.0f));
    const Foreign d = Make(46, -37.0f, 10.0f);
    Check("dagger: taken, turned round", d.ok && d.flipped && Near(d.low, -10.0f, 1e-5f) && Near(d.high, 37.0f, 1e-5f));
    Check("dagger: its blade along the def's +Z", d.def.spec.tip == 37.0f && d.def.spec.guard < d.def.spec.tip &&
                                                      d.def.spec.pommel == -10.0f);
    Check("dagger: one-hand, light, the tanto's share", !d.def.steersWithBoth && d.def.spec.mass < 0.5f &&
                                                           Near(d.damage, 0.6f, 1e-6f));
    Check("dagger: its class", std::strcmp(d.def.cls.name, kDaggerClass.name) == 0);
    Check("dagger: forward by default", d.def.defaultGrip == Grip::Forward && d.def.grips[0].allowed);
    float range[2];
    LitRange(46, -37.0f, 10.0f, range);
    Check("dagger: lit round its handle (the game's +Z)", range[0] < 0.0f && Near(range[1], 10.0f, 1e-5f));
    char text[600];
    DescribeTraits(d, text, sizeof(text));
    Check("dagger: the take's line says turned round and its layer",
          std::strstr(text, "blade at its low end") != nullptr && std::strstr(text, "collision layer blade") != nullptr);
    // A frame turned round and back is the same (the game's object frame from the def's).
    float frame[16], there[16], back[16];
    Frame(0.4f, 0.7f, 10.0f, 20.0f, 30.0f, frame);
    FlipFrame(d.flipped, frame, there);
    FlipFrame(d.flipped, there, back);
    bool same = there[10] == -frame[10];
    for (int i = 0; i < 16; ++i) same = same && back[i] == frame[i];
    Check("dagger: FlipFrame turns its Z and back", same);
    // The fire lance, as logged (box -126..142): a two-hand pole, the spear's shape, heavier.
    const Foreign lance = Make(47, -126.0f, 142.0f);
    Check("fire lance: a two-hand pole", lance.ok && lance.pole && !lance.heavy && lance.def.steersWithBoth &&
                                             IsPole(47) && IsLong(47));
    Check("fire lance: heavier than the spear", lance.def.spec.mass > Make(15, -126.0f, 142.0f).def.spec.mass);
    Check("fire lance: head, point and haft", lance.thrust > lance.damage && Near(lance.haft, kHaftShare, 1e-6f) &&
                                                  ZoneOf(lance, tsv::swing::kPoints - 1, true) == Zone::Point &&
                                                  ZoneOf(lance, 0, false) == Zone::Haft);
    const cl::Collider lc = cl::ColliderOf(lance.def);
    Check("fire lance: a pole on the layer, steel on wood", lc.build == cl::Build::Pole && lc.Whole() &&
                                                                lc.material == cl::Material::Steel &&
                                                                lc.haft == cl::Material::Wood);
    Check("fire lance: nopoles keeps it", !Takeable(47, false));
    // The torch: one-hand, wood, every hit a blow.
    const Foreign t = Make(54, -15.0f, 55.0f);
    Check("torch: taken, one-hand, blunt", t.ok && !t.def.steersWithBoth && t.blunt && !t.pole);
    Check("torch: its class", std::strcmp(t.def.cls.name, kTorchClass.name) == 0);
    const Shares ts = SharesOf(t);
    bool blows = ts.on && ts.blow;
    for (int i = 0; i < tsv::swing::kPoints; ++i) blows = blows && ts.blunt[i] && Near(ts.cut[i], 0.5f, 1e-6f);
    Check("torch: every hit a blow at its share", blows);
    const cl::Collider tc = cl::ColliderOf(t.def);
    Check("torch: a wooden blade on the layer, a sword's recoil", tc.build == cl::Build::Blade &&
                                                                      tc.material == cl::Material::Wood &&
                                                                      tc.haft == cl::Material::Wood &&
                                                                      cl::RecoilClass(tc) == tsv::recoil::Weapon::Sword &&
                                                                      cl::SparkSurface(tc.material) == cl::kSurfaceWood);
    // A sword still has an edge (no blunt shares), and the swords' layer stays the katana's steel.
    Check("saber: no blows", !SharesOf(Make(8, -18.0f, 82.0f)).on);
    // A gear katana rides only on a sword: never on a dagger or a torch.
    Check("gear: the two-word gate takes hook swords, not daggers or torches",
          Takeable(44, false) && !Takeable(46, true) && !Takeable(54, true));
    // The enemy_weapons.txt gate: take takes them all.
    const auto all = tsv::enemyweapons::ParseSwitch(true, "take");
    Check("gate: take takes the remaining types", Takeable(44, all) && Takeable(45, all) && Takeable(46, all) &&
                                                      Takeable(47, all) && Takeable(54, all));
}

// 2026-12-15/16, the owner (headset): "Shields need to be rotated 90 degrees clockwise when
// gripped", "rotate 90 degrees forwards if I hold it with the controller pointing up", and (L3
// marks 5 to 8) "how I want it to be when I hold it straight up". HoldShield: the solved hold, its
// long axis along the controller's handle (the thumb's line), its outer face ahead (the fingers'
// way), with live trims round it.
float Dot3(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
void Cross3(const float* a, const float* b, float* o) {
    o[0] = a[1] * b[2] - a[2] * b[1];
    o[1] = a[2] * b[0] - a[0] * b[2];
    o[2] = a[0] * b[1] - a[1] * b[0];
}
void Unit3(float* v) {
    const float n = std::sqrt(Dot3(v, v));
    for (int k = 0; k < 3; ++k) v[k] /= n;
}
// `v` less its part along the unit `f`.
void Across(const float* v, const float* f, float* o) {
    const float d = Dot3(v, f);
    for (int k = 0; k < 3; ++k) o[k] = v[k] - d * f[k];
}
// Turned clockwise (seen down `f`) by `deg` from `was` to `now`: the sine of the turn along +f.
float TurnAlong(const float* was, const float* now, const float* f) {
    float a[3], b[3], c[3];
    Across(was, f, a);
    Across(now, f, b);
    Cross3(a, b, c);
    const float n = std::sqrt(Dot3(a, a) * Dot3(b, b));
    return n > 1e-6f ? Dot3(c, f) / n : NAN;
}
// An OpenXR grip pose's turn (x, y, z, w) as the hand's fingers' way (-Y) and thumb (-Z), as
// NativeArms.h TargetFromGrip reads it, in the space the pose is in (Y up).
void HandFromGrip(const float q[4], float fingers[3], float thumb[3]) {
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    const float gy[3] = {2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w)};
    const float gz[3] = {2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)};
    for (int k = 0; k < 3; ++k) {
        fingers[k] = -gy[k];
        thumb[k] = -gz[k];
    }
}
// The shield's frame held by the hand `side` whose fingers and thumb are these (world, Y up).
bool HeldFrame(const Foreign& f, int side, const float fingers[3], const float thumb[3], float out[16]) {
    tsv::nativearms::HandTarget t{};
    for (int k = 0; k < 3; ++k) {
        t.wrist[k] = 0.0f;
        t.fingers[k] = fingers[k];
        t.thumb[k] = thumb[k];
    }
    float joint[16];
    Foreign held = f;
    ForSide(held, side);
    return tsv::dualwield::HandJoint(side, t, joint) &&
           tsv::weapon::FrameFromHand(held.def, side, Grip::Forward, 0.0f, joint, out);
}
// Mirrored across the player's own middle (the plane of up and `ahead`, both unit and level).
void Mirror(const float* v, const float* ahead, float* o) {
    const float up[3] = {0.0f, 1.0f, 0.0f};
    float side[3];
    Cross3(up, ahead, side);
    const float d = Dot3(v, side);
    for (int k = 0; k < 3; ++k) o[k] = v[k] - 2.0f * d * side[k];
}

void TestShieldRoll() {
    using tsv::enemyweapons::ParseSwitch;
    // The words: trims round the solved hold, none by default.
    const auto d = ParseSwitch(true, "take");
    Check("shield trims: none by default", d.shieldRoll == 0.0f && d.shieldRollLeft == 0.0f && d.shieldPitch == 0.0f &&
                                               d.shieldPitchLeft == 0.0f && kShieldRoll == 0.0f && kShieldPitch == 0.0f);
    const auto one = ParseSwitch(true, "take shield_roll 45");
    Check("shield roll: shield_roll sets both", one.shieldRoll == 45.0f && one.shieldRollLeft == 45.0f);
    const auto two = ParseSwitch(true, "shield_roll_left -60 take shield_roll 30");
    Check("shield roll: shield_roll_left the left alone", two.shieldRoll == 30.0f && two.shieldRollLeft == -60.0f);
    Check("shield roll: out of range ignored", ParseSwitch(true, "take shield_roll 400").shieldRoll == 0.0f);
    const auto p1 = ParseSwitch(true, "take shield_pitch -45");
    Check("shield pitch: shield_pitch sets both", p1.shieldPitch == -45.0f && p1.shieldPitchLeft == -45.0f);
    const auto p2 = ParseSwitch(true, "shield_pitch_left 0 take shield_pitch 60");
    Check("shield pitch: shield_pitch_left the left alone", p2.shieldPitch == 60.0f && p2.shieldPitchLeft == 0.0f);
    Check("shield pitch: out of range ignored", ParseSwitch(true, "take shield_pitch -200").shieldPitch == 0.0f);
    char text[1536];
    Check("shield trims: described", tsv::enemyweapons::DescribeSwitch(two, text, sizeof(text)) > 0 &&
                                         std::strstr(text, "solved hold") != nullptr &&
                                         std::strstr(text, "trimmed 30 deg (right) and -60 deg (left)") != nullptr);

    // Each hand's axes in its grip frame.
    for (int side = 0; side < 2; ++side) {
        float f[3], t[3], a[3];
        Check("shield hold: the hand's axes known, unit",
              ForearmInGrip(side, f) && ThumbInGrip(side, t) && TipAxisInGrip(side, a) && Near(Dot3(f, f), 1.0f, 1e-4f) &&
                  Near(Dot3(t, t), 1.0f, 1e-4f) && Near(Dot3(f, t), 0.0f, 1e-4f) && Near(Dot3(a, f), 0.0f, 1e-4f) &&
                  Near(Dot3(a, t), 0.0f, 1e-4f));
    }

    // Not a shield: nothing.
    Foreign sword = Make(8, -22.0f, 85.0f);
    const Foreign swordWas = sword;
    HoldShield(sword, 90.0f, 90.0f, 90.0f, 90.0f);
    ForSide(sword, 0);
    Check("shield hold: a sword is not touched",
          !sword.rolled && std::memcmp(sword.def.grips[0].pose, swordWas.def.grips[0].pose, sizeof(float) * 16) == 0);

    // A raised fist with the controller upright (the thumb up, the fingers level ahead), either
    // hand, facing four ways: the long axis stands up (along the controller's handle), the outer
    // face looks ahead, the inner side (the handle's) toward the player, the handle in the fist.
    for (const int type : {17, 18, 56}) {
        const Foreign made = Make(type, type == 18 ? -41.0f : type == 56 ? -17.0f : -31.0f,
                                  type == 18 ? 42.0f : type == 56 ? 17.0f : 31.0f);
        Foreign f = made;
        HoldShield(f, kShieldRoll, kShieldRoll, kShieldPitch, kShieldPitch);
        Check("shield hold: a shield is held per hand", made.ok && f.rolled);
        for (int side = 0; side < 2; ++side) {
            Check("shield hold: its handle stays in the hand", f.sidePose[side][12] == made.def.grips[0].pose[12] &&
                                                                   f.sidePose[side][13] == made.def.grips[0].pose[13] &&
                                                                   f.sidePose[side][14] == made.def.grips[0].pose[14]);
            Check("shield hold: still a frame", tsv::nativesword::Rigid(f.sidePose[side]));
            for (const float yaw : {0.0f, 90.0f, 200.0f, -45.0f}) {
                const float r = yaw * 0.0174532925f;
                const float ahead[3] = {std::sin(r), 0.0f, -std::cos(r)}, up[3] = {0.0f, 1.0f, 0.0f};
                float frame[16];
                Check("shield hold: framed from a raised fist", HeldFrame(f, side, ahead, up, frame));
                const float outer[3] = {-frame[4], -frame[5], -frame[6]};
                Check("shield hold: its long axis along the controller's handle (upright)",
                      Near(std::fabs(Dot3(frame + 8, up)), 1.0f, 1e-3f));
                Check("shield hold: its outer face ahead, its handle's side toward the player",
                      Dot3(outer, ahead) > 0.999f);
                Check("shield hold: its width across", Near(Dot3(frame, ahead), 0.0f, 1e-3f) &&
                                                           Near(Dot3(frame, up), 0.0f, 1e-3f));
            }
        }
        // Mirrored by the hands: the right hand's hold is the left's seen in a mirror (the long
        // axis and the outer face; the width turns over so the frame stays right-handed).
        {
            const float ahead[3] = {0.0f, 0.0f, -1.0f};
            float fl[3] = {0.3f, 0.4f, -0.8f}, tl[3];
            Unit3(fl);
            const float lean[3] = {0.8f, 0.6f, 0.0f};  // a thumb leant out, across the fingers
            Across(lean, fl, tl);
            Unit3(tl);
            float fr[3], tr[3], left[16], right[16], zm[3], om[3];
            Mirror(fl, ahead, fr);
            Mirror(tl, ahead, tr);
            Check("shield hold: framed in both hands", HeldFrame(f, 0, fl, tl, left) && HeldFrame(f, 1, fr, tr, right));
            Mirror(left + 8, ahead, zm);
            const float outerL[3] = {-left[4], -left[5], -left[6]};
            Mirror(outerL, ahead, om);
            Check("shield hold: the right hand's the left's in a mirror",
                  Dot3(zm, right + 8) > 0.999f && -Dot3(om, right + 4) > 0.999f);
            Check("shield hold: the long axis along the thumb's line, the face along the fingers, any wrist",
                  Near(std::fabs(Dot3(left + 8, tl)), 1.0f, 1e-3f) && Dot3(outerL, fl) > 0.999f &&
                      Near(std::fabs(Dot3(right + 8, tr)), 1.0f, 1e-3f) && -Dot3(right + 4, fr) > 0.999f);
        }
        // The owner's own marks (bout 348, the left controller's grip pose): mark 6 (08:33:57, the
        // tall shield) and mark 7 (08:34:46, the round one), the controller "straight up". Each in
        // the left hand, and mirrored into the right.
        const float marks[2][4] = {{0.074f, 0.649f, -0.748f, 0.121f}, {0.319f, 0.544f, -0.735f, 0.249f}};
        for (const auto& q : marks) {
            float fl[3], tl[3];
            HandFromGrip(q, fl, tl);
            float ahead[3] = {fl[0], 0.0f, fl[2]};
            Unit3(ahead);
            float fr[3], tr[3];
            Mirror(fl, ahead, fr);
            Mirror(tl, ahead, tr);
            const float up[3] = {0.0f, 1.0f, 0.0f};
            for (int side = 0; side < 2; ++side) {
                float frame[16];
                const bool ok = HeldFrame(f, side, side == 0 ? fl : fr, side == 0 ? tl : tr, frame);
                const float outer[3] = {-frame[4], -frame[5], -frame[6]};
                Check("shield hold: the marks: its long axis stands up", ok && std::fabs(Dot3(frame + 8, up)) > 0.95f);
                Check("shield hold: the marks: its outer face ahead", ok && Dot3(outer, ahead) > 0.95f);
            }
        }
        // The trims: shield_roll turns it clockwise round the fingers' way; shield_pitch 90 tips
        // it forward (the strapped hold for a forearm raised upright: the long axis along the
        // fingers' way, the outer face away from the thumb).
        Foreign trimmed = made;
        HoldShield(trimmed, 90.0f, 90.0f, 0.0f, 0.0f);
        Foreign pitched = made;
        HoldShield(pitched, 0.0f, 0.0f, 90.0f, 90.0f);
        for (int side = 0; side < 2; ++side) {
            float fg[3], tg[3];
            ForearmInGrip(side, fg);
            ThumbInGrip(side, tg);
            Check("shield roll: 90 degrees clockwise round the fingers' way",
                  Near(TurnAlong(f.sidePose[side] + 8, trimmed.sidePose[side] + 8, fg), 1.0f, 1e-3f));
            const float* p = pitched.sidePose[side];
            Check("shield pitch: 90 forward: the long axis along the fingers' way, the face away from the thumb",
                  Near(std::fabs(Dot3(p + 8, fg)), 1.0f, 1e-3f) && Near(Dot3(p + 4, tg), 1.0f, 1e-3f));
            Check("shield trims: the handle stays in the hand", trimmed.sidePose[side][14] == made.def.grips[0].pose[14] &&
                                                                    pitched.sidePose[side][14] == made.def.grips[0].pose[14]);
            if (type == 18) {
                char line[600];
                Check("shield hold: described", DescribeShieldHold(f, side, line, sizeof(line)) > 0 &&
                                                    std::strstr(line, "solved hold") != nullptr);
                std::printf("%s\n", line);
            }
        }
    }
}

// 2026-12-16, headset QA: "L hand round needs a symmetrical flip. R hand round needs to keep its
// position and rotate around the model's center 90 degrees either way so the sword cutout works
// correctly." The round shield is spun round its own face (shield_spin, clockwise as the player
// sees it); the left hand's default mirrors the right's.
void TestShieldSpin() {
    using tsv::enemyweapons::ParseSwitch;
    using tsv::enemyweapons::MirroredSpin;
    const auto d = ParseSwitch(true, "take");
    Check("shield spin: 90 in the right hand, its mirror (90) in the left",
          d.shieldSpin == 90.0f && d.shieldSpinLeft == 90.0f && kShieldSpin == 90.0f);
    Check("shield spin: the left follows the right's mirror", ParseSwitch(true, "take shield_spin -90").shieldSpinLeft == -90.0f &&
                                                                  ParseSwitch(true, "take shield_spin 0").shieldSpinLeft == 180.0f &&
                                                                  ParseSwitch(true, "take shield_spin 30").shieldSpinLeft == 150.0f);
    const auto own = ParseSwitch(true, "shield_spin_left 10 take shield_spin 30");
    Check("shield spin: shield_spin_left the left alone", own.shieldSpin == 30.0f && own.shieldSpinLeft == 10.0f);
    Check("shield spin: out of range ignored", ParseSwitch(true, "take shield_spin 999").shieldSpin == 90.0f);
    Check("shield spin: the mirror wraps", MirroredSpin(-170.0f) == -10.0f && MirroredSpin(-180.0f) == 0.0f &&
                                               MirroredSpin(180.0f) == 0.0f);
    char text[1536];
    Check("shield spin: described", tsv::enemyweapons::DescribeSwitch(d, text, sizeof(text)) > 0 &&
                                        std::strstr(text, "round shield spun 90 deg (right) and 90 deg (left)") != nullptr);

    const float up[3] = {0.0f, 1.0f, 0.0f}, ahead[3] = {0.0f, 0.0f, -1.0f};
    // Only the round shield spins: the tall shield and the buckler are as they were.
    for (const int type : {18, 56}) {
        const Foreign made = Make(type, type == 18 ? -41.0f : -17.0f, type == 18 ? 42.0f : 17.0f);
        Foreign plain = made, spun = made;
        HoldShield(plain, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
        HoldShield(spun, kShieldRoll, kShieldRoll, kShieldPitch, kShieldPitch, kShieldSpin, MirroredSpin(kShieldSpin));
        Check("shield spin: the tall shield and the buckler are not spun",
              spun.spinDeg[0] == 0.0f && spun.spinDeg[1] == 0.0f &&
                  std::memcmp(plain.sidePose, spun.sidePose, sizeof(plain.sidePose)) == 0);
    }
    const Foreign round = Make(17, -34.0f, 34.0f);
    Foreign none = round, held = round;
    HoldShield(none, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    HoldShield(held, kShieldRoll, kShieldRoll, kShieldPitch, kShieldPitch, kShieldSpin, MirroredSpin(kShieldSpin));
    Check("shield spin: the round shield spun in both hands", held.spinDeg[0] == 90.0f && held.spinDeg[1] == 90.0f);
    for (int side = 0; side < 2; ++side) {
        float was[16], now[16];
        Check("shield spin: framed from a raised fist",
              HeldFrame(none, side, ahead, up, was) && HeldFrame(held, side, ahead, up, now));
        const float cutWas[3] = {-was[0], -was[1], -was[2]}, cutNow[3] = {-now[0], -now[1], -now[2]};
        float left[3];
        Cross3(up, ahead, left);  // the player's left
        Check("shield spin: unspun, the cutout (its -X) at the player's left in either hand",
              Dot3(cutWas, left) > 0.999f);
        Check("shield spin: 90 clockwise puts it at the top, either hand", Dot3(cutNow, up) > 0.999f);
        Check("shield spin: clockwise as the player sees it from behind",
              Near(TurnAlong(cutWas, cutNow, ahead), 1.0f, 1e-3f));
        Check("shield spin: its face still ahead, its centre where it was",
              -Dot3(now + 4, ahead) > 0.999f && Near(now[12], was[12], 1e-4f) && Near(now[13], was[13], 1e-4f) &&
                  Near(now[14], was[14], 1e-4f));
    }
    // Any right-hand spin with the left's default: the left's cutout is the mirror of the right's,
    // for any wrist.
    float fl[3] = {0.3f, 0.4f, -0.8f}, tl[3];
    Unit3(fl);
    const float lean[3] = {0.8f, 0.6f, 0.0f};
    Across(lean, fl, tl);
    Unit3(tl);
    float fr[3], tr[3];
    Mirror(fl, ahead, fr);
    Mirror(tl, ahead, tr);
    for (const float spin : {90.0f, -90.0f, 30.0f, 0.0f, 175.0f}) {
        Foreign f = round;
        HoldShield(f, 0.0f, 0.0f, 0.0f, 0.0f, spin, MirroredSpin(spin));
        float l[16], r[16];
        Check("shield spin: framed in both hands", HeldFrame(f, 0, fl, tl, l) && HeldFrame(f, 1, fr, tr, r));
        const float cutL[3] = {-l[0], -l[1], -l[2]}, cutR[3] = {-r[0], -r[1], -r[2]};
        float mirrored[3];
        Mirror(cutR, ahead, mirrored);
        Check("shield spin: the left's cutout the mirror of the right's", Dot3(mirrored, cutL) > 0.999f);
    }
}

int main() {
    TestShieldSpin();
    TestShieldRoll();
    TestRemainingRows();
    TestTraitsAndGrip();
    TestBruteGear();
    TestInherits();
    TestWords();
    TestDef();
    TestGrips();
    TestHolder();
    TestRules();
    TestWrites();
    TestFollow();
    TestCome();
    TestHeldForEveryGate();
    TestGripHold();
    TestPoles();
    TestStops();
    TestHeldSide();
    std::printf("foreign_weapon_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
