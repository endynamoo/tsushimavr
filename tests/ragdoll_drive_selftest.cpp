// Offline checks for the ragdoll's game side, its pure part (src/game/RagdollDrive.h,
// docs/RAGDOLL.md phase B3, 2026-12-08):
// 1. ragdoll.txt's words.
// 2. The gates: off, downed, far, a finisher, the cap, allies.
// 3. The job's parent table, and each joint's owner; role maps that do not fit the tree refused.
// 4. The matrices: a bone to rows and back, the affine inverse (scaled too).
// 5. The write: no move is no change; a role's joint lands on the ragdoll's pose; what hangs
//    under it (a finger, a toe, the skull's children) keeps its place relative to it; joints
//    above the pelvis keep the clip.
// 6. The whole round: a synthetic 30-joint rig, the clip read through a turned and moved world
//    matrix, the ragdoll stepped and blended, written back, and read again = the blended pose.
// 7. The world's clock: stalls, pauses, Mushin's x0.10, no catch-up.
// 8. The ground grid from rays, holes filled.
// 9. The write check, and the blow's units.

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "game/RagdollDrive.h"

using namespace tsv::ragdoll;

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
bool NearV(Vec3 a, Vec3 b, float t) { return Length(a - b) <= t; }
bool SameRot(Quat a, Quat b, float t = 1e-4f) { return 1.0f - std::fabs(QDot(a, b)) <= t; }

// --- A synthetic rig: 30 joints ---------------------------------------------------------------------
// 0 root, 1-2 above the pelvis, 3 pelvis, 4 spine, 5 abdomen, 6 spine, 7 chest, 8 neck, 9 skull,
// 10 under the skull; 11 left clavicle, 12-14 left arm and hand, 15 a left finger; 16-20 the
// right; 21-23 left leg and foot, 24 a toe; 25-28 the right; 29 a prop on the root.
constexpr uint32_t kN = 30;
const int32_t kParents[kN] = {-1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 7, 11, 12, 13, 14,
                              7, 16, 17, 18, 19, 3, 21, 22, 23, 3, 25, 26, 27, 0};
const RigMap kSynth = {kN, "synthetic", {3, 5, 7, 8, 9, 12, 13, 14, 17, 18, 19, 21, 22, 23, 25, 26, 27}};

// World places (m) of each joint, a man standing at the origin facing +X (left +Y).
Vec3 Place(int j) {
    static const Vec3 at[kN] = {
        V3(0, 0, 0),          V3(0, 0, 0.5f),        V3(0, 0, 0.9f),        V3(0, 0, 1.00f),
        V3(0, 0, 1.05f),      V3(0, 0, 1.10f),       V3(0, 0, 1.20f),       V3(0, 0, 1.30f),
        V3(0, 0, 1.50f),      V3(0, 0, 1.62f),       V3(0.05f, 0, 1.70f),   V3(0, 0.10f, 1.45f),
        V3(0, 0.20f, 1.45f),  V3(0, 0.22f, 1.16f),   V3(0, 0.23f, 0.92f),   V3(0.02f, 0.23f, 0.84f),
        V3(0, -0.10f, 1.45f), V3(0, -0.20f, 1.45f),  V3(0, -0.22f, 1.16f),  V3(0, -0.23f, 0.92f),
        V3(0.02f, -0.23f, 0.84f), V3(0, 0.09f, 0.95f), V3(0.01f, 0.09f, 0.52f), V3(0, 0.09f, 0.09f),
        V3(0.12f, 0.09f, 0.02f), V3(0, -0.09f, 0.95f), V3(0.01f, -0.09f, 0.52f), V3(0, -0.09f, 0.09f),
        V3(0.12f, -0.09f, 0.02f), V3(0.3f, 0, 0.2f)};
    return at[j];
}
Quat Turn(int j) { return AxisAngle(V3(0.3f + 0.1f * j, -0.7f, 0.2f * (j % 3) + 0.1f), 0.4f + 0.37f * j); }

// The job's world matrix: turned 30 degrees about Z, moved, in cm.
void WorldMatrix(float w[16]) {
    Bone b;
    b.q = AxisAngle(V3(0, 0, 1), 30.0f * kDeg);
    b.p = V3(5.0f, -2.0f, 0.3f);
    BoneToRows(b, 100.0f, w);
}

// The model-space joints (cm) for world bones `bones`, through `world`.
void ModelJoints(const Bone* bones, const float world[16], float* out) {
    float inv[16];
    InverseAffine(world, inv);
    for (uint32_t j = 0; j < kN; ++j) {
        float m[16];
        BoneToRows(bones[j], 100.0f, m);
        MulRows(m, inv, out + j * 16);
    }
}

void StandingBones(Bone* bones) {
    for (uint32_t j = 0; j < kN; ++j) {
        bones[j].p = Place(static_cast<int>(j));
        bones[j].q = Turn(static_cast<int>(j));
    }
}

// A joint's world bone from model rows and the world matrix.
Bone WorldBone(const float* model, const float world[16]) {
    float m[16];
    MulRows(model, world, m);
    Bone b;
    BoneFromRows(m, 0.01f, &b);
    return b;
}

void TestWords() {
    Check("words: no file is off", ParseSwitch(false, "on").mode == Mode::Off);
    Check("words: an empty file probes", ParseSwitch(true, "").mode == Mode::Probe);
    Check("words: on", ParseSwitch(true, "on").mode == Mode::On);
    Check("words: off wins after on", ParseSwitch(true, "on off").mode == Mode::Off);
    const Switch s = ParseSwitch(true, "ON max 3 range 20 blend 0 gravity 12 substeps 4 stall 100 hit 2 quiet # x");
    Check("words: all of them", s.mode == Mode::On && s.most == 3 && s.range == 2000.0f && s.blendMs == 0.0f &&
                                    s.gravity == 12.0f && s.substeps == 4 && Near(s.stall, 0.1f, 1e-6f) &&
                                    s.hit == 2.0f && s.quiet);
    const Switch bad = ParseSwitch(true, "max 9 range 0 substeps 40 gravity x stall 5");
    Check("words: out of range ignored", bad.most == 4 && bad.range == 3000.0f && bad.substeps == 8 &&
                                             bad.gravity == 9.81f && bad.stall == 0.25f);
    const Config c = ConfigOf(s);
    Check("words: the solver's config", c.substeps == 4 && c.gravity.z == -12.0f);
    char text[320];
    Check("words: described", DescribeSwitch(s, text, sizeof(text)) > 0 && std::strstr(text, "ON") != nullptr);
}

void TestGates() {
    Switch s = ParseSwitch(true, "on max 2 range 30");
    Death d;
    d.from = 0;
    d.to = 3;
    d.distance = 500.0f;
    Check("gates: a death near is taken", Judge(s, d) == Skip::None);
    Check("gates: off", Judge(Switch{}, d) == Skip::Off);
    Death downed = d;
    downed.to = 2;
    Check("gates: downed without the mod's kill", Judge(s, downed) == Skip::NotDead);
    downed.modKill = true;
    Check("gates: downed by the mod's killing hit", Judge(s, downed) == Skip::None);
    Death again = d;
    again.from = 3;
    Check("gates: already dead", Judge(s, again) == Skip::NotDead);
    Death far = d;
    far.distance = 3100.0f;
    Check("gates: far", Judge(s, far) == Skip::Far);
    Death unknown = d;
    unknown.distance = NAN;
    Check("gates: an unknown distance is not far", Judge(s, unknown) == Skip::None);
    Death full = d;
    full.live = 2;
    Check("gates: the cap", Judge(s, full) == Skip::Full);
    Death pair = d;
    pair.finisher = true;
    Check("gates: a finisher", Judge(s, pair) == Skip::Finisher);
    Death ally = d;
    ally.allyOrAnimal = true;
    Check("gates: an ally", Judge(s, ally) == Skip::Ally);
    Check("gates: named", std::strlen(SkipName(Skip::NoRig)) > 3);
}

void TestTree() {
    Check("tree: the synthetic rig is complete", Complete(kSynth));
    Check("tree: valid", ParentsValid(kParents, kN));
    int32_t p[kN];
    std::memcpy(p, kParents, sizeof(p));
    p[5] = 9;
    Check("tree: a parent after its child refused", !ParentsValid(p, kN));
    std::memcpy(p, kParents, sizeof(p));
    p[0] = 3;
    Check("tree: the first is a root", !ParentsValid(p, kN));
    std::memcpy(p, kParents, sizeof(p));
    for (int j = 20; j < 29; ++j) p[j] = -1;
    Check("tree: more than 8 roots refused", !ParentsValid(p, kN));
    Check("tree: null and short refused", !ParentsValid(nullptr, kN) && !ParentsValid(kParents, 1));

    int8_t owner[kN];
    Check("tree: owners", Owners(kParents, kN, kSynth, owner));
    Check("tree: above the pelvis is the clip's", owner[0] == -1 && owner[1] == -1 && owner[2] == -1 &&
                                                       owner[29] == -1);
    Check("tree: the pelvis and the spine joint over it", owner[3] == kPelvis && owner[4] == kPelvis);
    Check("tree: the skull's child, the clavicle", owner[10] == kHead && owner[11] == kChest);
    Check("tree: fingers and toes", owner[15] == kHandL && owner[20] == kHandR && owner[24] == kFootL &&
                                        owner[28] == kFootR);
    Check("tree: the limbs", owner[13] == kForearmL && owner[22] == kShinL && owner[26] == kShinR);

    RigMap swapped = kSynth;
    swapped.role[kForearmL] = 18;  // the right forearm's joint: not under the left upper arm
    Check("tree: a forearm not under its upper arm refused", !Owners(kParents, kN, swapped, owner));
    RigMap twice = kSynth;
    twice.role[kNeck] = 7;  // the chest's joint
    Check("tree: two roles on one joint refused", !Owners(kParents, kN, twice, owner));
    RigMap hand = kSynth;
    hand.role[kHandL] = 12;  // the hand above the forearm
    Check("tree: a hand above its forearm refused", !Owners(kParents, kN, hand, owner));
    RigMap counted = kSynth;
    counted.joints = kN + 1;
    Check("tree: a count not the table's refused", !Owners(kParents, kN, counted, owner));
    Check("tree: Above", Above(kParents, kN, 3, 15) && !Above(kParents, kN, 16, 15) && Above(kParents, kN, 7, 7));
}

void TestMatrices() {
    Bone b;
    b.q = AxisAngle(Unit(V3(1, 2, 3)), 1.1f);
    b.p = V3(0.4f, -1.2f, 2.0f);
    float m[16];
    BoneToRows(b, 100.0f, m);
    Bone back;
    Check("matrices: rows back to a bone", BoneFromRows(m, 0.01f, &back) && NearV(back.p, b.p, 1e-5f) &&
                                               SameRot(back.q, b.q));
    float inv[16], id[16];
    Check("matrices: inverse", InverseAffine(m, inv));
    MulRows(m, inv, id);
    Check("matrices: m x m^-1 = 1", IdentityRows(id, 1e-4f));
    float scaled[16];
    std::memcpy(scaled, m, sizeof(m));
    for (int i = 0; i < 12; ++i) scaled[i] *= 1.3f;
    Check("matrices: a scaled inverse", InverseAffine(scaled, inv));
    MulRows(inv, scaled, id);
    Check("matrices: m^-1 x m = 1 (scaled)", IdentityRows(id, 1e-4f));
    float flat[16] = {};
    flat[15] = 1.0f;
    Check("matrices: a flat matrix refused", !InverseAffine(flat, inv));
}

// The clip's world pose and the model joints for it.
struct Rigged {
    Bone bones[kN];
    float world[16];
    std::vector<float> joints = std::vector<float>(kN * 16);
};
Rigged MakeRigged() {
    Rigged r;
    StandingBones(r.bones);
    WorldMatrix(r.world);
    ModelJoints(r.bones, r.world, r.joints.data());
    return r;
}

void TestWrite() {
    Rigged r = MakeRigged();
    Pose clip;
    Check("write: the clip is read", ReadPose(r.joints.data(), kN, r.world, kSynth, 0.01f, &clip));
    Check("write: the read clip is the world pose", NearV(clip.bone[kPelvis].p, Place(3), 1e-5f) &&
                                                        SameRot(clip.bone[kHandL].q, Turn(14)));
    int8_t owner[kN];
    Owners(kParents, kN, kSynth, owner);

    // No move: nothing changes.
    float d[kRoles][16];
    uint32_t have = 0;
    Check("write: deltas", RoleDeltas(clip, clip, r.world, 0.01f, d, &have) && have == kAllRoles);
    bool ident = true;
    for (int i = 0; i < kRoles; ++i) ident = ident && IdentityRows(d[i], 2e-4f);
    Check("write: no move is the identity", ident);

    // The left hand moved and turned; the pelvis lifted.
    Pose moved = clip;
    moved.bone[kHandL].p = clip.bone[kHandL].p + V3(0.1f, 0.2f, 0.3f);
    moved.bone[kHandL].q = AxisAngle(V3(0, 1, 0), 0.7f) * clip.bone[kHandL].q;
    moved.bone[kPelvis].p = clip.bone[kPelvis].p + V3(0, 0, 0.2f);
    Check("write: deltas of a move", RoleDeltas(clip, moved, r.world, 0.01f, d, &have));
    std::vector<float> buf = r.joints;
    const int n = ApplyDeltas(buf.data(), kN, owner, d, have);
    Check("write: every owned joint moved", n == static_cast<int>(kN) - 4);
    const Bone hand = WorldBone(buf.data() + 14 * 16, r.world);
    Check("write: the hand lands on the new pose", NearV(hand.p, moved.bone[kHandL].p, 1e-4f) &&
                                                       SameRot(hand.q, moved.bone[kHandL].q));
    const Bone finger = WorldBone(buf.data() + 15 * 16, r.world);
    const Vec3 before = Unrotate(clip.bone[kHandL].q, Place(15) - clip.bone[kHandL].p);
    const Vec3 after = Unrotate(hand.q, finger.p - hand.p);
    Check("write: the finger keeps its place on the hand", NearV(before, after, 1e-4f));
    const Bone spine = WorldBone(buf.data() + 4 * 16, r.world);
    Check("write: the spine joint over the pelvis lifts with it", NearV(spine.p, Place(4) + V3(0, 0, 0.2f), 1e-4f));
    bool untouched = true;
    for (int j : {0, 1, 2, 29}) {
        for (int i = 0; i < 16; ++i) untouched = untouched && buf[j * 16 + i] == r.joints[j * 16 + i];
    }
    Check("write: the root and above keep the clip", untouched);
    const Bone forearm = WorldBone(buf.data() + 13 * 16, r.world);
    Check("write: a role not moved stays", NearV(forearm.p, Place(13), 1e-4f));

    const float origin[3] = {0, 0, 0};
    Check("write: sane", SaneJoints(buf.data(), kN, origin, 600.0f));
    std::vector<float> bad = buf;
    bad[7 * 16 + 13] = NAN;
    Check("write: a NaN is not sane", !SaneJoints(bad.data(), kN, origin, 600.0f));
    bad = buf;
    bad[7 * 16 + 12] = 900.0f;
    Check("write: a joint 9 m away is not sane", !SaneJoints(bad.data(), kN, origin, 600.0f));
}

// The whole round on the synthetic rig: read, simulate, blend, write, read again.
void TestRound() {
    Rigged r = MakeRigged();
    int8_t owner[kN];
    Owners(kParents, kN, kSynth, owner);
    Pose clip;
    ReadPose(r.joints.data(), kN, r.world, kSynth, 0.01f, &clip);
    Ragdoll rd;
    Config c = ConfigOf(ParseSwitch(true, "on"));
    Check("round: Init on the synthetic rig", rd.Init(clip, nullptr, 0.0f, c, Ground::Flat(0.0f)));
    rd.ApplyHit(clip.bone[kChest].p, V3(-25, 0, 0), 1.0f);
    float worst = 0.0f, worstTurn = 0.0f, fingerOff = 0.0f;
    bool allRead = true;
    Clock clock;
    double wall = 10.0;
    clock.Next(wall, 1.0f, 0.25f);
    for (int frame = 0; frame < 180; ++frame) {
        wall += 1.0 / 90.0;
        rd.SetTargets(clip);
        rd.Step(clock.Next(wall, 1.0f, 0.25f));
        Pose rag, out;
        rd.GetPose(&rag);
        BlendPose(clip, rag, BlendWeight(rd.Time(), 150.0f), &out);
        float d[kRoles][16];
        uint32_t have = 0;
        std::vector<float> buf = r.joints;
        if (!RoleDeltas(clip, out, r.world, 0.01f, d, &have)) {
            allRead = false;
            break;
        }
        ApplyDeltas(buf.data(), kN, owner, d, have);
        Pose again;
        if (!ReadPose(buf.data(), kN, r.world, kSynth, 0.01f, &again)) {
            allRead = false;
            break;
        }
        for (int k = 0; k < kRoles; ++k) {
            worst = std::fmax(worst, Length(again.bone[k].p - out.bone[k].p));
            worstTurn = std::fmax(worstTurn, 1.0f - std::fabs(QDot(again.bone[k].q, out.bone[k].q)));
        }
        const Bone hand = WorldBone(buf.data() + 19 * 16, r.world);
        const Bone finger = WorldBone(buf.data() + 20 * 16, r.world);
        const Vec3 rel = Unrotate(hand.q, finger.p - hand.p);
        const Vec3 rel0 = Unrotate(clip.bone[kHandR].q, Place(20) - clip.bone[kHandR].p);
        fingerOff = std::fmax(fingerOff, Length(rel - rel0));
    }
    Pose last;
    rd.GetPose(&last);
    Check("round: every frame read back", allRead);
    Check("round: the written pose reads back as the blend (0.1 mm)", worst < 1e-4f);
    Check("round: and turns", worstTurn < 1e-4f);
    Check("round: the finger rides its hand", fingerOff < 1e-4f);
    Check("round: the body fell (pelvis under 40 cm after 2 s)", last.bone[kPelvis].p.z < 0.4f);
    Check("round: toppled backwards (the head behind the pelvis)",
          last.bone[kHead].p.x < last.bone[kPelvis].p.x);
    std::printf("round: the pelvis rests at %.2f m, head %.2f m behind it; the readback within %.5f m\n",
                last.bone[kPelvis].p.z, last.bone[kPelvis].p.x - last.bone[kHead].p.x, worst);
}

void TestClock() {
    Clock c;
    Check("clock: the first job steps nothing", c.Next(1.0, 1.0f, 0.25f) == 0.0f);
    Check("clock: a frame", Near(c.Next(1.0 + 1.0 / 90.0, 1.0f, 0.25f), 1.0f / 90.0f, 1e-5f));
    Check("clock: Mushin's x0.10", Near(c.Next(1.0 + 2.0 / 90.0, 0.1f, 0.25f), 0.1f / 90.0f, 1e-6f));
    Check("clock: a stall steps nothing", c.Next(2.0, 1.0f, 0.25f) == 0.0f && c.stalls() == 1);
    Check("clock: after the stall, a frame again", Near(c.Next(2.011, 1.0f, 0.25f), 0.011f, 1e-5f));
    Check("clock: a pause (scale 0)", c.Next(2.022, 0.0f, 0.25f) == 0.0f);
    Check("clock: an unread scale", c.Next(2.033, NAN, 0.25f) == 0.0f);
    Check("clock: time going back", c.Next(2.0, 1.0f, 0.25f) == 0.0f);
    Check("clock: a fast scale is capped at 2", Near(c.Next(2.01, 5.0f, 0.25f), 0.02f, 1e-5f));
}

void TestGround() {
    float h[9] = {100, 101, 102, 100, NAN, 102, 100, 101, 102};
    Ground g;
    Check("ground: a grid with a hole", FieldFromRays(h, 500.0f, 600.0f, 120.0f, 0.01f, &g));
    float z = 0.0f;
    Vec3 n;
    Check("ground: the hole takes the middle", g.At(5.0f, 6.0f, &z, &n) && Near(z, 1.01f, 1e-4f));
    Check("ground: the slope's normal leans back", g.At(5.3f, 6.3f, &z, &n) && n.x < 0.0f && n.z > 0.99f);
    Check("ground: a corner", g.At(3.8f, 4.8f, &z, &n) && Near(z, 1.00f, 1e-4f));
    float few[9] = {NAN, NAN, 3.0f, NAN, NAN, NAN, 4.0f, NAN, NAN};
    Check("ground: under 3 hits refused", !FieldFromRays(few, 0, 0, 120.0f, 0.01f, &g));
}

void TestStickAndBlow() {
    StickCheck good;
    for (int i = 0; i < 12; ++i) good.Add(i == 3 ? 12.0f : 0.5f);
    Check("stick: it sticks", good.Known() && good.Ok() && good.matched() == 11);
    StickCheck bad;
    bool ok = true;
    for (int i = 0; i < 10; ++i) ok = bad.Add(20.0f);
    Check("stick: it does not", bad.Known() && !ok && !bad.Ok());
    StickCheck early;
    for (int i = 0; i < 5; ++i) early.Add(20.0f);
    Check("stick: not known before 10", !early.Known() && early.Ok());
    StickCheck nan;
    nan.Add(NAN);
    Check("stick: NaN is no check", nan.checks() == 0);

    const float at[3] = {100, 200, 150}, move[3] = {2500, 0, 0};
    const Blow b = BlowFrom(at, move, 2.0f, 0.5f);
    Check("blow: metres and m/s", b.known && NearV(b.at, V3(1, 2, 1.5f), 1e-6f) && NearV(b.velocity, V3(25, 0, 0), 1e-5f) &&
                                      Near(b.power, 1.0f, 1e-6f));
    const float bad3[3] = {NAN, 0, 0};
    Check("blow: a NaN is not known", !BlowFrom(bad3, move, 1.0f, 1.0f).known);
    Check("blow: no power counts as 1", Near(BlowFrom(at, move, 0.0f, 1.0f).power, 1.0f, 1e-6f));
}

}  // namespace

int main() {
    TestWords();
    TestGates();
    TestTree();
    TestMatrices();
    TestWrite();
    TestRound();
    TestClock();
    TestGround();
    TestStickAndBlow();
    std::printf("ragdoll_drive_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
