// Offline checks for the ragdoll after death (src/game/RagdollAlive.h, docs/RAGDOLL.md "Alive after
// death", 2026-12-18):
// 1. ragdoll.txt's new words (impulse, lift, spin, push, corpse_cut, keep).
// 2. The dramatic death: the throw x impulse with lift, the spin from a cut across, the bounds, and a
//    simulated man thrown farther than before but not flown off.
// 3. The solver's whole-body spin.
// 4. The live corpses' budget (HandBack) and the waits (RetryOf).
// 5. Touch: the contact, the pushes (hand, blade, body on body), the wake rule, the corpse's cut.
// 6. A sleeping corpse woken by a hand's push, and not by a hand resting on him.

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/RagdollAlive.h"

using namespace tsv::ragdoll;
using namespace tsv::ragdoll::alive;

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

// A man standing at the origin, facing +X (left +Y), in metres (as ragdoll_selftest's).
Pose Standing() {
    const Vec3 at[kRoles] = {
        V3(0, 0, 1.00f),      V3(0, 0, 1.10f),      V3(0, 0, 1.30f),      V3(0, 0, 1.50f),
        V3(0, 0, 1.62f),      V3(0, 0.20f, 1.45f),  V3(0, 0.22f, 1.16f),  V3(0, 0.23f, 0.92f),
        V3(0, -0.20f, 1.45f), V3(0, -0.22f, 1.16f), V3(0, -0.23f, 0.92f), V3(0, 0.09f, 0.95f),
        V3(0.01f, 0.09f, 0.52f), V3(0, 0.09f, 0.09f), V3(0, -0.09f, 0.95f), V3(0.01f, -0.09f, 0.52f),
        V3(0, -0.09f, 0.09f)};
    Pose p;
    for (int r = 0; r < kRoles; ++r) {
        p.bone[r].p = at[r];
        p.bone[r].q = AxisAngle(V3(0.3f + 0.1f * r, -0.7f, 0.2f * (r % 3) + 0.1f), 0.4f + 0.37f * r);
        p.valid |= 1u << r;
    }
    return p;
}

void TestWords() {
    const Switch d = ParseSwitch(true, "on");
    Check("words: the dramatic defaults", d.impulse == 1.35f && d.lift == 0.45f && d.spin == 1.0f && d.push == 1.0f &&
                                              d.corpseCut == 350.0f && d.keep == 1500.0f);
    const Switch s = ParseSwitch(true, "on impulse 2 lift 0.6 spin 0.5 push 1.5 corpse_cut 500 keep 10");
    Check("words: all of the new ones", s.impulse == 2.0f && s.lift == 0.6f && s.spin == 0.5f && s.push == 1.5f &&
                                            s.corpseCut == 500.0f && s.keep == 1000.0f);
    const Switch z = ParseSwitch(true, "on push 0 corpse_cut 0 spin 0 impulse 0 lift 0");
    Check("words: zero is none", z.push == 0.0f && z.corpseCut == 0.0f && z.spin == 0.0f && z.impulse == 0.0f &&
                                     z.lift == 0.0f);
    const Switch bad = ParseSwitch(true, "on impulse 9 lift 3 spin x push -1 corpse_cut 5000 keep 1");
    Check("words: out of range ignored", bad.impulse == 1.35f && bad.lift == 0.45f && bad.spin == 1.0f &&
                                             bad.push == 1.0f && bad.corpseCut == 350.0f && bad.keep == 1500.0f);
    Check("words: a change is a change", !(ParseSwitch(true, "on spin 2") == d));
    char text[640];
    Check("words: described", DescribeSwitch(s, text, sizeof(text)) > 0 && std::strstr(text, "spin x0.50") != nullptr &&
                                  std::strstr(text, "within 10 m") != nullptr);
}

Blow BlowAt(Vec3 atM, Vec3 velocity, float power) {
    const float at[3] = {atM.x * 100.0f, atM.y * 100.0f, atM.z * 100.0f};
    const float v[3] = {velocity.x * 100.0f, velocity.y * 100.0f, velocity.z * 100.0f};
    return BlowFrom(at, v, power, 1.0f);
}

void TestKick() {
    const Vec3 centre = V3(0, 0, 1.0f);
    const Blow none{};
    const Kick k = DeathKick(none, V3(2.0f, 0, 0.5f), centre, 1.35f, 0.45f, 1.0f);
    Check("kick: the throw x impulse along the ground", Near(k.throwV.x, 2.7f, 1e-4f) && Near(k.throwV.y, 0.0f, 1e-6f));
    Check("kick: lift of it up (ThrowOf's own lift replaced)", Near(k.throwV.z, 2.7f * 0.45f, 1e-4f));
    Check("kick: no blow, no spin", Length(k.spin) == 0.0f && k.pointScale == 1.35f);
    const Kick cap = DeathKick(none, V3(5.0f, 0, 0), centre, 2.0f, 1.0f, 1.0f);
    Check("kick: at most 6 m/s along the ground and 2.5 up",
          Near(Length(V3(cap.throwV.x, cap.throwV.y, 0)), kThrowMost, 1e-3f) && Near(cap.throwV.z, kMostUp, 1e-4f));
    Check("kick: impulse 1 and lift 0.25 are ThrowOf's throw",
          Near(DeathKick(none, V3(2.0f, 1.0f, 0), centre, 1.0f, 0.25f, 0.0f).throwV.z, std::sqrt(5.0f) * 0.25f, 1e-4f));

    // A cut across the chest's right side, 10 m/s along +X, power 1.
    const Blow cut = BlowAt(V3(0, -0.3f, 1.3f), V3(10, 0, 0), 1.0f);
    const Kick s = DeathKick(cut, Vec3{}, centre, 1.35f, 0.45f, 1.0f);
    const Vec3 axis = Cross(V3(0, -0.3f, 0.3f), V3(1, 0, 0));
    const float want = kSpinPerHit * Clamp(10.0f / kThrowRefSpeed, kThrowLeast, kThrowMore) * Length(axis) / kSpinLever;
    std::printf("kick: a 10 m/s cut 30 cm right of and above his middle spins him at %.2f rad/s\n", Length(s.spin));
    Check("kick: a cut off his middle spins him about the lever x the way", Near(Length(s.spin), want, 1e-3f) &&
                                                                              Dot(Unit(s.spin), Unit(axis)) > 0.999f);
    Check("kick: through his middle, no spin",
          Length(DeathKick(BlowAt(centre, V3(10, 0, 0), 1.0f), Vec3{}, centre, 1, 0, 1).spin) == 0.0f);
    Check("kick: spin 0 is none", Length(DeathKick(cut, Vec3{}, centre, 1.35f, 0.45f, 0.0f).spin) == 0.0f);
    Check("kick: a man who lay already (share 0) is not spun",
          Length(DeathKick(cut, Vec3{}, centre, 1.35f, 0.45f, 1.0f, 0.0f).spin) == 0.0f);
    const Kick heavy = DeathKick(BlowAt(V3(0, -0.3f, 1.3f), V3(10, 0, 0), 1.6f), Vec3{}, centre, 1.35f, 0.45f, 1.0f);
    Check("kick: a heavier blow spins more", Length(heavy.spin) > Length(s.spin) * 1.5f);
    const Kick wild = DeathKick(BlowAt(V3(0, -0.5f, 1.6f), V3(40, 0, 0), 4.0f), Vec3{}, centre, 3.0f, 1.5f, 3.0f);
    Check("kick: the spin is capped", Near(Length(wild.spin), kMostSpin, 1e-3f));
    const Kick nan = DeathKick(BlowAt(V3(0, -0.3f, 1.3f), V3(10, 0, 0), 1.0f), V3(NAN, 0, 0), V3(NAN, 0, 0), NAN, NAN, 1.0f);
    Check("kick: NaNs give nothing, never a NaN", Finite(nan.throwV) && Finite(nan.spin) && Length(nan.spin) == 0.0f);
    const HitTuning t = DramaTuning(1.35f);
    Check("kick: the blow's push at the point x impulse", Near(t.share, 0.6f * 1.35f, 1e-5f) && Near(t.most, 270.0f, 1e-3f));
    Check("kick: a bad scale keeps the tuning", DramaTuning(NAN).share == HitTuning{}.share);
}

// The synthetic man on flat ground at gravity 16 (the owner's), a 10 m/s cut across the chest's side at
// power 2 (the owner's `hit 2`): how far and how high his pelvis goes, the old death against the new.
struct Flight {
    float far = 0.0f, high = 0.0f;
    float down = 99.0f;  // s until his head is under 0.5 m
    bool asleep = false, finite = true;
};
Flight Fly(float impulse, float lift, float spin) {
    const Pose clip = Standing();
    Switch sw = ParseSwitch(true, "on gravity 16 hit 2");
    Ragdoll rd;
    rd.Init(clip, nullptr, 0.0f, ConfigOf(sw), Ground::Flat(0.0f));
    const float atCm[3] = {0, -25, 135}, moveCmS[3] = {1000, 0, 0};
    Blow b = BlowFrom(atCm, moveCmS, 1.0f, sw.hit);
    const Kick k = DeathKick(b, ThrowOf(b, V3(1, 0, 0), sw.hit), clip.bone[kAbdomen].p, impulse, lift, spin);
    rd.ApplyHit(b.at, b.velocity, b.power, DramaTuning(k.pointScale));
    if (Length(k.throwV) > 0.0f) rd.ApplyImpulse(clip.bone[kPelvis].p, k.throwV * rd.config().mass, -1, 1.0f);
    if (Length(k.spin) > 0.0f) rd.ApplySpin(k.spin, clip.bone[kPelvis].p);  // as RagdollGame: at the hips
    Flight f;
    const float z0 = clip.bone[kPelvis].p.z;
    for (int i = 0; i < 90 * 8; ++i) {
        if (rd.Time() < rd.config().limp) rd.SetTargets(clip);
        f.finite = rd.Step(1.0f / 90.0f) && f.finite;
        Pose p;
        rd.GetPose(&p);
        f.high = std::fmax(f.high, p.bone[kPelvis].p.z - z0);
        if (f.down > 90.0f && p.bone[kHead].p.z < 0.5f) f.down = rd.Time();
    }
    Pose p;
    rd.GetPose(&p);
    const Vec3 d = p.bone[kPelvis].p - clip.bone[kPelvis].p;
    f.far = std::sqrt(d.x * d.x + d.y * d.y);
    f.asleep = rd.asleep();
    return f;
}

void TestDramaticFall() {
    const Flight before = Fly(1.0f, 0.25f, 0.0f);
    const Flight thrown = Fly(1.35f, 0.45f, 0.0f);
    const Flight after = Fly(1.35f, 0.45f, 1.0f);
    std::printf("drama: the pelvis ends %.2f m away (rose %.2f m, head down at %.2f s) before; %.2f m (rose %.2f m) "
                "with the new throw; %.2f m (rose %.2f m, head down at %.2f s) with the spin too; asleep %s\n",
                before.far, before.high, before.down, thrown.far, thrown.high, after.far, after.high, after.down,
                after.asleep ? "yes" : "no");
    Check("drama: the new throw goes farther than the old death", thrown.far > before.far + 0.2f);
    Check("drama: and higher", thrown.high > before.high);
    Check("drama: the spin topples him sooner", after.down < before.down - 0.05f);
    Check("drama: bounded (under the 3 m leash)", after.far < 3.0f && thrown.far < 3.0f);
    Check("drama: he leaves the ground a little, no flight", after.high < 0.6f && thrown.high < 0.6f);
    Check("drama: finite, and he comes to rest", after.finite && after.asleep && thrown.finite && thrown.asleep);
}

void TestSpin() {
    Ragdoll rd;
    Config c;
    c.gravity = Vec3{};
    rd.Init(Standing(), nullptr, 0.0f, c, Ground{});
    const Vec3 centre = V3(0, 0, 1.0f), omega = V3(0, 0, 2.0f);
    Check("spin: a ready ragdoll takes it", rd.ApplySpin(omega, centre));
    bool rigid = true;
    for (int i = 0; i < kBodies; ++i) {
        const Vec3 want = Cross(omega, rd.body(i).x - centre);
        rigid = rigid && Length(rd.body(i).v - want) < 1e-4f && Length(rd.body(i).w - omega) < 1e-5f;
    }
    Check("spin: every body as one turning thing", rigid);
    Check("spin: a NaN is refused", !rd.ApplySpin(V3(NAN, 0, 0), centre));
    Ragdoll cold;
    Check("spin: not before Init", !cold.ApplySpin(omega, centre));
}

void TestBudget() {
    SlotView v[6];
    const double now = 100.0;
    for (int i = 0; i < 6; ++i) {
        v[i].used = v[i].judged = v[i].writes = true;
        v[i].start = now - 1.0 + 0.1 * i;  // all younger than 2 s
        v[i].distanceCm = 300.0f;
    }
    Check("budget: six young, near, moving corpses: none goes", HandBack(v, 6, 1500.0f, now).slot < 0);
    v[3].start = now - 5.0;
    v[1].start = now - 3.0;
    HandBackPick p = HandBack(v, 6, 1500.0f, now);
    Check("budget: the oldest goes, eased (near and drawn)", p.slot == 3 && p.ease);
    v[4].asleep = true;
    p = HandBack(v, 6, 1500.0f, now);
    Check("budget: the oldest asleep before the oldest awake", p.slot == 4 && p.ease);
    v[2].distanceCm = 1600.0f;
    v[5].distanceCm = 1800.0f;
    p = HandBack(v, 6, 1500.0f, now);
    Check("budget: the farthest beyond `keep`, at once (no one sees it)", p.slot == 5 && !p.ease);
    v[5].asleep = true;
    v[5].distanceCm = 900.0f;
    p = HandBack(v, 6, 1500.0f, now);
    Check("budget: the farthest asleep beyond 8 m first (SlotToFree)", p.slot == 2 || p.slot == 5);
    v[0].writes = false;
    p = HandBack(v, 6, 1500.0f, now);
    Check("budget: one that writes nothing goes first, at once", p.slot == 0 && !p.ease);
    v[0].leaving = true;
    v[2].leaving = v[5].leaving = true;
    p = HandBack(v, 6, 1500.0f, now);
    Check("budget: one going back already is not picked again", p.slot != 0 && p.slot != 2 && p.slot != 5);
    for (SlotView& s : v) s.live = true;
    Check("budget: never a living man's moment", HandBack(v, 6, 1500.0f, now).slot < 0);
    SlotView unknown[1];
    unknown[0].used = unknown[0].judged = unknown[0].writes = unknown[0].asleep = true;
    unknown[0].start = 0.0;
    p = HandBack(unknown, 1, 1500.0f, now);
    Check("budget: a distance not known is eased (it may be near)", p.slot == 0 && p.ease);

    // The waits.
    Check("wait: a slot free at once goes now", RetryOf(WaitFor::Slot, 1000, 1000, 1000) == Retry::Now);
    Check("wait: no slot yet waits", RetryOf(WaitFor::Slot, 1500, 1000, 0) == Retry::Wait);
    Check("wait: no slot after 0.8 s is dropped", RetryOf(WaitFor::Slot, 1801, 1000, 0) == Retry::Drop);
    Check("wait: the finisher holds him: waits", RetryOf(WaitFor::Finisher, 9000, 1000, 0) == Retry::Wait);
    Check("wait: let go 0.3 s ago: still settles", RetryOf(WaitFor::Finisher, 9300, 1000, 9000) == Retry::Wait);
    Check("wait: let go 0.4 s ago: taken", RetryOf(WaitFor::Finisher, 9400, 1000, 9000) == Retry::Now);
    Check("wait: a pair move over 15 s: dropped", RetryOf(WaitFor::Finisher, 16500, 1000, 0) == Retry::Drop);
}

Shape Capsule(Vec3 a, Vec3 b, float r, Vec3 v = Vec3{}) {
    Shape s;
    s.a = a;
    s.b = b;
    s.radius = r;
    s.va = s.vb = v;
    return s;
}

void TestTouch() {
    // His forearm lies along X at 10 cm up; a hand comes down on it at 1 m/s.
    const Shape arm = Capsule(V3(0, 0, 0.1f), V3(0.3f, 0, 0.1f), 0.045f);
    const Shape hand = Capsule(V3(0.15f, 0, 0.22f), V3(0.15f, 0, 0.18f), 0.05f, V3(0, 0, -1.0f));
    Contact c = Meet(hand, arm);
    Check("touch: the hand meets the forearm", c.met && Near(c.depth, 0.015f, 1e-4f) && Near(c.along, 0.5f, 1e-4f));
    Check("touch: the normal goes from the hand into him", Near(c.normal.z, -1.0f, 1e-4f));
    Check("touch: the closing speed", Near(Dot(c.rel, c.normal), 1.0f, 1e-4f));
    Vec3 j = PushOf(By::Hand, c, 1.5f, 1.0f);
    Check("touch: a hand carries the limb at its speed", Near(j.z, -1.5f, 1e-4f) && Near(j.x, 0.0f, 1e-6f));
    Check("touch: push 2 doubles it", Near(PushOf(By::Hand, c, 1.5f, 2.0f).z, -3.0f, 1e-4f));
    Check("touch: push 0 is none", Length(PushOf(By::Hand, c, 1.5f, 0.0f)) == 0.0f);
    const Shape resting = Capsule(hand.a, hand.b, 0.05f, V3(0, 0, -0.1f));
    Check("touch: a hand resting on him pushes nothing", Length(PushOf(By::Hand, Meet(resting, arm), 1.5f, 1.0f)) == 0.0f);
    const Shape leaving = Capsule(hand.a, hand.b, 0.05f, V3(0, 0, 1.0f));
    Check("touch: a hand going away pushes nothing", Length(PushOf(By::Hand, Meet(leaving, arm), 1.5f, 1.0f)) == 0.0f);
    Check("touch: apart, no contact", !Meet(Capsule(V3(0, 0, 1), V3(0, 0, 2), 0.05f), arm).met);
    const Contact chest = Meet(Capsule(V3(0, 0, 0.5f), V3(0, 0, 0.3f), 0.05f, V3(0, 0, -6.0f)),
                               Capsule(V3(-0.2f, 0, 0.2f), V3(0.2f, 0, 0.2f), 0.14f));
    Check("touch: at most 40 N s at once", Near(Length(PushOf(By::Foot, chest, 22.0f, 1.0f)), kMostTouch, 1e-3f));

    // A blade slicing across the forearm at 6 m/s along Y, through its line.
    const Shape blade = Capsule(V3(0.15f, 0, 0.3f), V3(0.15f, 0, -0.5f), 0.02f, V3(0, 6.0f, 0));
    c = Meet(blade, arm);
    Check("touch: a blade through the limb's line meets it", c.met && Finite(c.normal) && Near(Length(c.normal), 1.0f, 1e-4f));
    j = PushOf(By::Blade, c, 1.5f, 1.0f);
    Check("touch: a blade drags the limb along its way at 0.35", Near(j.y, 1.5f * 6.0f * kBladeShare, 1e-3f) &&
                                                                    Near(j.x, 0.0f, 1e-5f));
    Check("touch: a blade's entry at 6 m/s cuts an arm", CutsCorpse(By::Blade, c, false, 350.0f, kBForearmL));
    Check("touch: the arm's side", CutAtBody(kBForearmL) == CutAt::ArmL && CutAtBody(kBUpperArmR) == CutAt::ArmR &&
                                       CutAtBody(kBHead) == CutAt::Neck && CutAtBody(kBChest) == CutAt::None);
    Check("touch: not while it is still in him", !CutsCorpse(By::Blade, c, true, 350.0f, kBForearmL));
    Check("touch: not his chest", !CutsCorpse(By::Blade, c, false, 350.0f, kBChest));
    Check("touch: not slower than corpse_cut", !CutsCorpse(By::Blade, c, false, 700.0f, kBForearmL));
    Check("touch: corpse_cut 0 never", !CutsCorpse(By::Blade, c, false, 0.0f, kBHead));
    Check("touch: a hand never cuts", !CutsCorpse(By::Hand, c, false, 350.0f, kBHead));

    // Body on body: a falling forearm (2 m/s down) on a lying chest.
    const Shape lying = Capsule(V3(-0.2f, 0, 0.15f), V3(0.2f, 0, 0.15f), 0.14f);
    const Shape falling = Capsule(V3(0, -0.15f, 0.30f), V3(0, 0.15f, 0.30f), 0.045f, V3(0, 0, -2.0f));
    c = Meet(falling, lying);
    j = BodyPush(c, 1.3f, 18.0f, 1.0f);
    Check("bodies: the one below is pushed down, the faller (its opposite) up", c.met && j.z < 0.0f);
    const float meff = 1.3f * 18.0f / 19.3f;
    Check("bodies: enough that they close no more, and part at the overlap's pace",
          Near(-j.z, meff * (2.0f + std::fmin(c.depth * kSeparate, kMostSeparate)), 1e-3f));
    const Shape parting = Capsule(falling.a, falling.b, 0.045f, V3(0, 0, 3.0f));
    Check("bodies: parting fast already: nothing", Length(BodyPush(Meet(parting, lying), 1.3f, 18.0f, 1.0f)) == 0.0f);
    const Shape still = Capsule(falling.a, falling.b, 0.045f);
    const Vec3 rest = BodyPush(Meet(still, lying), 1.3f, 18.0f, 1.0f);
    Check("bodies: an overlap at rest parts slowly", rest.z < 0.0f && Length(rest) < meff * kMostSeparate + 1e-3f);
    Check("bodies: push 0 is none", Length(BodyPush(c, 1.3f, 18.0f, 0.0f)) == 0.0f);

    // The wake rule.
    Check("wake: a sleeper wakes for 0.15 m/s or more", Takes(true, V3(0, 0, 0.3f), 2.0f) &&
                                                          !Takes(true, V3(0, 0, 0.29f), 2.0f));
    Check("wake: an awake body takes small pushes", Takes(false, V3(0, 0, 0.05f), 2.0f));
    Check("wake: nothing is nothing", !Takes(false, Vec3{}, 2.0f) && !Takes(true, V3(NAN, 0, 0), 2.0f) &&
                                          !Takes(false, V3(1, 0, 0), 0.0f));
}

void TestWakeOnTouch() {
    // He falls limp and sleeps; a hand resting on him does not wake him, a push does.
    Ragdoll rd;
    Config c = ConfigOf(ParseSwitch(true, "on gravity 16"));
    rd.Init(Standing(), nullptr, 0.0f, c, Ground::Flat(0.0f));
    rd.ApplyImpulse(V3(0, 0, 1.3f), V3(-60, 0, 0), kBChest, 0.0f);
    int frames = 0;
    while (!rd.asleep() && frames < 90 * 10) {
        rd.Step(1.0f / 90.0f);
        ++frames;
    }
    Check("wake: he lies asleep first", rd.asleep());
    Vec3 a, b;
    rd.Capsule(kBChest, &a, &b);
    const Ragdoll::Body& chest = rd.body(kBChest);
    Shape body = Capsule(a, b, chest.radius);
    const Vec3 mid = alive::Lerp(a, b, 0.5f);
    // A hand beside his chest, coming at it across the ground.
    const Vec3 side = Unit(Cross(Unit(b - a), V3(0, 0, 1)), V3(0, 1, 0));
    const Vec3 at = mid + side * (chest.radius + 0.04f);
    const Shape resting = Capsule(at - V3(0, 0, 0.05f), at + V3(0, 0, 0.05f), 0.05f, side * -0.2f);
    const Vec3 none = PushOf(By::Hand, Meet(resting, body), chest.mass, 1.0f);
    Check("wake: a resting hand gives nothing to take", !Takes(true, none, chest.mass));
    const Shape pushing = Capsule(resting.a, resting.b, 0.05f, side * -1.0f);
    const Contact ct = Meet(pushing, body);
    const Vec3 j = PushOf(By::Hand, ct, chest.mass, 1.0f);
    Check("wake: a push is taken", Takes(true, j, chest.mass));
    Pose before;
    rd.GetPose(&before);
    rd.ApplyImpulse(ct.at, j, kBChest, 0.0f);
    Check("wake: the impulse wakes him", !rd.asleep());
    for (int i = 0; i < 45; ++i) rd.Step(1.0f / 90.0f);
    Pose after;
    rd.GetPose(&after);
    const float moved = Length(after.bone[kChest].p - before.bone[kChest].p);
    std::printf("wake: a 1 m/s hand at his chest's side moved it %.1f cm in 0.5 s\n", moved * 100.0f);
    Check("wake: his chest moves", moved > 0.005f);
    for (int i = 0; i < 90 * 10 && !rd.asleep(); ++i) rd.Step(1.0f / 90.0f);
    Check("wake: and he sleeps again", rd.asleep());
}

// Fourteen corpses in one heap (six ordinary ones and eight in pieces): the ball round each leaves out no contact, and
// what a pass over all of them costs.
void TestHeap() {
    constexpr int kMen = kMostLive;
    static Shape shape[kMen][kBodies];
    uint32_t seed = 7;
    const auto next = [&](float lo, float hi) {
        seed = seed * 1664525u + 1013904223u;
        return lo + (hi - lo) * static_cast<float>(seed >> 8) / 16777216.0f;
    };
    for (auto& man : shape) {
        const Vec3 at = V3(next(-1.2f, 1.2f), next(-1.2f, 1.2f), next(0.0f, 0.4f));
        for (Shape& s : man) {
            s.a = at + V3(next(-0.8f, 0.8f), next(-0.8f, 0.8f), next(0.0f, 0.3f));
            s.b = s.a + V3(next(-0.3f, 0.3f), next(-0.3f, 0.3f), next(-0.1f, 0.1f));
            s.radius = next(0.04f, 0.14f);
        }
    }
    int met[2] = {}, asked[2] = {};
    double us[2] = {};
    for (int way = 0; way < 2; ++way) {
        const auto t = std::chrono::steady_clock::now();
        for (int round = 0; round < 50; ++round) {
            Ball ball[kMen];
            for (int i = 0; i < kMen; ++i) ball[i] = BallOf(shape[i], kBodies);
            for (int i = 0; i < kMen; ++i) {
                for (int k = i + 1; k < kMen; ++k) {
                    for (int bi = 0; bi < kBodies; ++bi) {
                        if (way == 1 && !MayMeet(shape[i][bi], ball[k])) continue;
                        for (int bk = 0; bk < kBodies; ++bk) {
                            ++asked[way];
                            met[way] += Meet(shape[i][bi], shape[k][bk]).met ? 1 : 0;
                        }
                    }
                }
            }
        }
        us[way] = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t).count() / 50.0;
    }
    std::printf("heap: %d corpses within 1.2 m, all awake: %d pairs of shapes in %.0f us; with the ball %d in %.0f us; %d met\n", kMen,
                asked[0] / 50, us[0], asked[1] / 50, us[1], met[0] / 50);
    Check("heap: the ball leaves out no contact", met[0] == met[1] && met[0] > 0 && asked[1] <= asked[0]);
    const Ball far_ = BallOf(shape[0], kBodies);
    Shape away;
    away.a = away.b = far_.centre + V3(far_.radius + 0.2f, 0, 0);
    away.radius = 0.1f;
    Check("heap: one that does not reach him is not asked", !MayMeet(away, far_));
}

}  // namespace

int main() {
    TestHeap();
    TestWords();
    TestKick();
    TestDramaticFall();
    TestSpin();
    TestBudget();
    TestTouch();
    TestWakeOnTouch();
    std::printf("ragdoll_alive_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
