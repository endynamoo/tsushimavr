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
// 10. The tree by Jin's names (the 653- and 650-joint rigs of the 2026-12-11 log), the owners'
//     reach, the death's throw (how far a hard cut pushes him) and freeing slots.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <utility>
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
    Check("words: out of range ignored", bad.most == 6 && bad.range == 3000.0f && bad.substeps == 8 &&
                                             bad.gravity == 13.0f && bad.stall == 0.25f);
    const Config c = ConfigOf(s);
    Check("words: the solver's config", c.substeps == 4 && c.gravity.z == -12.0f);
    // `acts` and `act` (KillShape.h): on by default; a word after them that is not theirs is its own.
    const Switch shipped = ParseSwitch(true, "on\nlive\nhit 2\ngravity 16\n");
    Check("words: the shipped file: acts on, none forced", shipped.acts && shipped.act == -1);
    Check("words: acts off leaves the ragdoll on", !ParseSwitch(true, "on acts off").acts &&
                                                        ParseSwitch(true, "on acts off").mode == Mode::On);
    Check("words: acts on after acts off", ParseSwitch(true, "on acts off acts on").acts);
    const Switch forced = ParseSwitch(true, "on act timber gravity 16");
    Check("words: act timber", forced.act == static_cast<int>(tsv::killshape::Act::Timber) && forced.acts &&
                                   forced.gravity == 16.0f);
    const Switch odd = ParseSwitch(true, "on act fly acts gravity 16 act");
    Check("words: an unknown act, acts with no value, act at the end: ignored",
          odd.act == -1 && odd.acts && odd.gravity == 16.0f && odd.mode == Mode::On);
    char said[900];
    Check("words: said", DescribeSwitch(forced, said, sizeof(said)) > 0 && std::strstr(said, "forced: timber") != nullptr);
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
    Check("gates: a downed man is never taken (bout 368)", Judge(s, downed) == Skip::NotDead);
    Death ended = d;
    ended.from = 2;
    Check("gates: his suffering ended, he is taken", Judge(s, ended) == Skip::None);
    Death unseen = d;
    unseen.from = -1;
    Check("gates: not known alive first", Judge(s, unseen) == Skip::NotDead);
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


// --- The tree by Jin's names (2026-12-11) ---------------------------------------------------------------
// The live log of 2026-12-11 13:34-13:36: seven corpses, "the job's parent table has 4 entries,
// not 653" (and "not 650"), none in the rig's header, nothing written. The 653- and 650-joint rigs
// mapped by Jin's hashes as: pelvis 2, abdomen 4, chest 8, neck 9, head 14, left upper arm 533,
// forearm 538, hand 544, right upper arm 568, forearm 573, hand 579, left thigh 602, shin 603,
// foot 604, right thigh 617, shin 618, foot 619.
constexpr int16_t kLogged[kRoles] = {2, 4, 8, 9, 14, 533, 538, 544, 568, 573, 579, 602, 603, 604, 617, 618, 619};

uint64_t JinHash(int j) { return 0x1000000ull + static_cast<uint64_t>(j) * 7919ull; }
uint64_t OwnHash(int k) { return 0xABC0000000ull + static_cast<uint64_t>(k); }

// Jin: 655 joints with kJinRig's roles and kJinRoleLast's blocks (a tree of that shape).
struct JinRigT {
    std::vector<uint64_t> hashes;
    std::vector<int32_t> parents;
    std::vector<int8_t> owner;
};
JinRigT MakeJin() {
    JinRigT j;
    for (uint32_t i = 0; i < kJinRig.joints; ++i) j.hashes.push_back(JinHash(static_cast<int>(i)));
    Blocks b;
    b.why = BlockWhy::Ok;
    for (int r = 0; r < kRoles; ++r) b.last[r] = kJinRoleLast[r];
    j.parents.resize(kJinRig.joints);
    j.owner.resize(kJinRig.joints);
    TreeFromBlocks(b, kJinRig, kJinRig.joints, j.parents.data());
    Owners(j.parents.data(), kJinRig.joints, kJinRig, j.owner.data());
    return j;
}

// An enemy rig of `count` joints in Jin's order whose roles land on kLogged: between two roles
// (in Jin's order) his joints are Jin's of that gap, `own` of his own right after the role's
// joint when the gap is longer (a helmet under the head), the gap's last Jin joints dropped when
// shorter; after the last role, Jin's tail cut to fit. `jinOf` gets each joint's Jin index (-1 own).
std::vector<uint64_t> MakeEnemy(uint32_t count, std::vector<int>* jinOf) {
    std::vector<int> order;  // roles by Jin index
    for (int r = 0; r < kRoles; ++r) order.push_back(r);
    for (size_t a = 0; a < order.size(); ++a)
        for (size_t b = a + 1; b < order.size(); ++b)
            if (kJinRig.role[order[b]] < kJinRig.role[order[a]]) std::swap(order[a], order[b]);
    std::vector<int> out;
    int own = 0;
    // Before the first role.
    const int first = kJinRig.role[order[0]], firstHis = kLogged[order[0]];
    for (int j = 0; j < first && static_cast<int>(out.size()) < firstHis; ++j) {
        if (j == 0 || first - j <= firstHis - static_cast<int>(out.size())) out.push_back(j);
    }
    for (size_t k = 0; k < order.size(); ++k) {
        const int jr = kJinRig.role[order[k]];
        out.push_back(jr);
        const int nextJin = k + 1 < order.size() ? kJinRig.role[order[k + 1]] : static_cast<int>(kJinRig.joints);
        const int nextHis = k + 1 < order.size() ? kLogged[order[k + 1]] : static_cast<int>(count);
        const int jinGap = nextJin - jr - 1, hisGap = nextHis - static_cast<int>(out.size());
        for (int e = 0; e < hisGap - jinGap; ++e) out.push_back(-1 - own++);
        for (int j = jr + 1; j < nextJin && static_cast<int>(out.size()) < nextHis; ++j) out.push_back(j);
    }
    std::vector<uint64_t> h;
    jinOf->clear();
    for (int v : out) {
        h.push_back(v >= 0 ? JinHash(v) : OwnHash(-1 - v));
        jinOf->push_back(v >= 0 ? v : -1);
    }
    return h;
}

void TestBlocks() {
    const JinRigT jin = MakeJin();
    Check("blocks: Jin's shape is a tree that fits his roles",
          ParentsValid(jin.parents.data(), kJinRig.joints) && jin.owner[513] == kHandL && jin.owner[494] == kChest &&
              jin.owner[540] == kChest && jin.owner[620] == kFootR && jin.owner[640] == -1);
    for (uint32_t count : {653u, 650u}) {
        std::vector<int> jinOf;
        const std::vector<uint64_t> his = MakeEnemy(count, &jinOf);
        bool placed = his.size() == count;
        RigMap rig{};
        uint64_t roleHash[kRoles];
        for (int r = 0; r < kRoles; ++r) roleHash[r] = JinHash(kJinRig.role[r]);
        placed = placed && MapByHash(his.data(), count, roleHash, "enemy", &rig);
        for (int r = 0; r < kRoles && placed; ++r) placed = rig.role[r] == kLogged[r];
        char name[96];
        std::snprintf(name, sizeof(name), "blocks %u: the rig maps as the log's", count);
        Check(name, placed);
        if (!placed) continue;
        // The job's table had 4 entries: the old path had nothing. The blocks by name:
        const Blocks b = BlocksByName(his.data(), count, rig, jin.hashes.data(), kJinRig.joints, kJinRig, kJinRoleLast);
        std::snprintf(name, sizeof(name), "blocks %u: found", count);
        Check(name, b.ok());
        std::vector<int32_t> parents(count);
        std::vector<int8_t> owner(count);
        std::snprintf(name, sizeof(name), "blocks %u: a tree that fits the roles", count);
        Check(name, TreeFromBlocks(b, rig, count, parents.data()) && Owners(parents.data(), count, rig, owner.data()));
        int wrong = 0, ownHead = 0, owned = 0;
        for (uint32_t i = 0; i < count; ++i) {
            if (jinOf[i] >= 0) wrong += owner[i] != jin.owner[jinOf[i]] ? 1 : 0;
            else if (i > static_cast<uint32_t>(kLogged[kHead]) && i < 60) ownHead += owner[i] == kHead ? 1 : 0;
            owned += owner[i] >= 0 ? 1 : 0;
        }
        std::snprintf(name, sizeof(name), "blocks %u: every joint of Jin's name owned as on Jin", count);
        Check(name, wrong == 0);
        std::snprintf(name, sizeof(name), "blocks %u: his own joints under the head go with the head (%d)", count, b.own);
        Check(name, b.own > 30 && ownHead == b.own);
        std::printf("blocks %u: %d of his own, head %d..%d, chest %d..%d, left leg %d..%d, %d of %u owned\n", count,
                    b.own, rig.role[kHead], b.last[kHead], rig.role[kChest], b.last[kChest], rig.role[kThighL],
                    b.last[kThighL], owned, count);
    }
    // A joint of Jin's head block moved after the left arm: refused (Outside).
    {
        std::vector<int> jinOf;
        std::vector<uint64_t> his = MakeEnemy(653, &jinOf);
        RigMap rig{};
        uint64_t roleHash[kRoles];
        for (int r = 0; r < kRoles; ++r) roleHash[r] = JinHash(kJinRig.role[r]);
        MapByHash(his.data(), 653, roleHash, "enemy", &rig);
        std::swap(his[100], his[560]);  // a head joint into the left arm's block and back
        const Blocks b = BlocksByName(his.data(), 653, rig, jin.hashes.data(), kJinRig.joints, kJinRig, kJinRoleLast);
        Check("blocks: a joint of a block's name outside it refused", !b.ok() && b.why == BlockWhy::Outside);
        Check("blocks: no tree from refused blocks", !TreeFromBlocks(b, rig, 653, std::vector<int32_t>(653).data()));
        Check("blocks: no Jin refused",
              BlocksByName(his.data(), 653, rig, nullptr, kJinRig.joints, kJinRig, kJinRoleLast).why == BlockWhy::Input);
        Check("blocks: named", std::strlen(BlockWhyName(BlockWhy::Crossed)) > 5);
    }
    // The synthetic 30-joint rig as both Jin and him: its own tree back.
    {
        int16_t last[kRoles];
        for (int r = 0; r < kRoles; ++r) {
            int e = kSynth.role[r];
            for (uint32_t j = kSynth.role[r] + 1; j < kN && Above(kParents, kN, kSynth.role[r], static_cast<int>(j)); ++j)
                e = static_cast<int>(j);
            last[r] = static_cast<int16_t>(e);
        }
        uint64_t h[kN];
        for (uint32_t j = 0; j < kN; ++j) h[j] = JinHash(static_cast<int>(j));
        const Blocks b = BlocksByName(h, kN, kSynth, h, kN, kSynth, last);
        int32_t parents[kN];
        int8_t mine[kN], theirs[kN];
        const bool ok = b.ok() && TreeFromBlocks(b, kSynth, kN, parents) && Owners(parents, kN, kSynth, mine) &&
                        Owners(kParents, kN, kSynth, theirs) && std::memcmp(mine, theirs, kN) == 0;
        Check("blocks: the synthetic rig's owners back from its blocks", ok);
        // Crossed: Jin's left forearm block made to run into the right arm (past its upper arm's).
        int16_t bad[kRoles];
        std::memcpy(bad, last, sizeof(bad));
        bad[kForearmL] = 20;
        const Blocks c = BlocksByName(h, kN, kSynth, h, kN, kSynth, bad);
        Check("blocks: crossed blocks refused", c.why == BlockWhy::Crossed);
    }
}

void TestOwnersReach() {
    Rigged r = MakeRigged();
    int8_t owner[kN];
    Owners(kParents, kN, kSynth, owner);
    int worst = -1;
    float cm = 0.0f;
    const int beyond = FarOwned(r.joints.data(), kN, owner, kSynth, kOwnReachCm, &worst, &cm);
    Check("reach: a body's owners are near their roles", beyond == 0 && cm < 60.0f && OwnersReach(beyond, kN));
    std::vector<float> moved = r.joints;
    moved[15 * 16 + 12] += 400.0f;  // a finger 4 m off its hand
    const int far2 = FarOwned(moved.data(), kN, owner, kSynth, kOwnReachCm, &worst, &cm);
    Check("reach: a joint 4 m from its role is counted", far2 == 1 && worst == 15 && cm > 300.0f);
    Check("reach: one in 30 is too many", !OwnersReach(far2, kN));
    Check("reach: one in 653 is a prop", OwnersReach(1, 653) && !OwnersReach(14, 653));
}

// --- The death's throw ---------------------------------------------------------------------------------
void TestThrow() {
    const float at[3] = {0, 0, 130}, cut[3] = {0, 1000, 0};  // a 10 m/s cut across, him in +X from Jin
    const Blow b = BlowFrom(at, cut, 1.0f, 2.5f);
    const Vec3 t = ThrowOf(b, V3(150, 0, 0), 2.5f);
    const float flat = Length(V3(t.x, t.y, 0));
    Check("throw: hit 2.5, a 10 m/s cut: 2.5 m/s", Near(flat, 2.5f, 1e-3f) && Near(t.z, 0.25f * 2.5f, 1e-3f));
    Check("throw: half the blade's way, half away from Jin", t.x > 1.0f && t.y > 1.0f && Near(t.x, t.y, 1e-3f));
    const Blow none{};
    const Vec3 g = ThrowOf(none, V3(0, -300, 0), 2.5f);
    Check("throw: the game's kill, from Jin at 1.5 m/s", Near(g.y, -1.5f, 1e-4f) && Near(g.x, 0.0f, 1e-4f));
    Check("throw: no way, no throw", Length(ThrowOf(none, V3(0, 0, 0), 2.5f)) == 0.0f);
    Check("throw: hit 0 is none", Length(ThrowOf(b, V3(1, 0, 0), 0.0f)) == 0.0f);
    const float fast[3] = {3000, 0, 0};
    const Vec3 m = ThrowOf(BlowFrom(at, fast, 3.0f, 4.0f), V3(1, 0, 0), 4.0f);
    Check("throw: capped at 6 m/s", Near(Length(V3(m.x, m.y, 0)), kThrowMost, 1e-3f));
    Check("throw: a NaN way from Jin still throws along the blade",
          Length(ThrowOf(b, V3(NAN, 0, 0), 2.5f)) > 2.0f);

    // How far it throws a body: the synthetic man, a 10 m/s cut of power 1 at hit 2.5, 4 s.
    Rigged r = MakeRigged();
    Pose clip;
    ReadPose(r.joints.data(), kN, r.world, kSynth, 0.01f, &clip);
    const auto run = [&](Vec3 throwV, Vec3 blade, float power) {
        Ragdoll rd;
        const Config c = ConfigOf(ParseSwitch(true, "on"));
        rd.Init(clip, nullptr, 0.0f, c, Ground::Flat(0.0f));
        if (Length(blade) > 0.0f) rd.ApplyHit(clip.bone[kChest].p, blade, power);
        if (Length(throwV) > 0.0f) rd.ApplyImpulse(clip.bone[kPelvis].p, throwV * rd.config().mass, -1, 1.0f);
        for (int f = 0; f < 360; ++f) {
            rd.SetTargets(clip);
            rd.Step(1.0f / 90.0f);
        }
        Pose p;
        rd.GetPose(&p);
        const Vec3 d = p.bone[kPelvis].p - clip.bone[kPelvis].p;
        return std::sqrt(d.x * d.x + d.y * d.y);
    };
    const Vec3 blade = b.velocity;
    const Vec3 thrown = ThrowOf(b, V3(1, 0, 0), 2.5f);
    const float before = run(Vec3{}, blade, b.power), after = run(thrown, blade, b.power);
    std::printf("throw: a 10 m/s cut at hit 2.5 moves the pelvis %.2f m without the throw, %.2f m with it (%.1f m/s)\n",
                before, after, Length(thrown));
    Check("throw: the body is pushed 1 to 2.5 m", after >= 1.0f && after <= 2.5f);
    Check("throw: farther than the blow alone", after > before + 0.5f);
}

void TestFreeing() {
    SlotView v[6];
    Check("free: none used, none freed", SlotToFree(v, 6) < 0);
    for (int i = 0; i < 6; ++i) {
        v[i].used = v[i].judged = v[i].writes = true;
        v[i].start = 10.0 + i;
        v[i].distanceCm = 300.0f;
    }
    Check("free: all writing and near, none freed", SlotToFree(v, 6) < 0);
    v[4].asleep = true;
    v[4].distanceCm = 900.0f;
    v[2].asleep = true;
    v[2].distanceCm = 1500.0f;
    Check("free: the farthest asleep beyond 8 m", SlotToFree(v, 6) == 2);
    v[5].writes = false;
    v[3].writes = false;
    Check("free: one writing nothing first, the oldest", SlotToFree(v, 6) == 3);
    v[3].live = true;
    Check("free: never a live one", SlotToFree(v, 6) == 5);
    v[5].judged = false;
    Check("free: nor one not judged yet", SlotToFree(v, 6) == 2);
    Check("free: asleep at 15 m stays", !ReleaseFar(v[2]));
    v[2].distanceCm = 2100.0f;
    Check("free: asleep at 21 m goes", ReleaseFar(v[2]));
    v[2].asleep = false;
    Check("free: awake at 21 m stays", !ReleaseFar(v[2]));
    Check("free: the cap is 6 by default", ParseSwitch(true, "on").most == 6 && kMostLive >= 6);
    Check("free: bodies in pieces have eight places more, and `max` cannot ask for them",
          kMostLive == kMostOrdinary + 8 && ParseSwitch(true, "on max 6").most == 6 && ParseSwitch(true, "on max 7").most == 6);
}


// --- Blow-ups (2026-12-11 14:10: one corpse slid at 7 m/s, one rose 1 m, two given back over 6 m) ---
void TestBlowUps() {
    // A spike in the grid (a ray on another man's shoulder, 150 cm up) is a hole.
    float h[9] = {100, 101, 102, 100, 250, 102, 100, 101, 102};
    Ground g;
    float z = 0.0f;
    Vec3 n;
    Check("spike: the grid is made", FieldFromRays(h, 500.0f, 600.0f, 120.0f, 0.01f, &g));
    Check("spike: a hit 1.5 m up is a hole (the middle)", g.At(5.0f, 6.0f, &z, &n) && Near(z, 1.01f, 1e-4f) && n.z > 0.99f);
    float most[9] = {100, 250, 250, 250, 250, 250, 250, 101, 102};
    Check("spike: a high majority is the ground", FieldFromRays(most, 500.0f, 600.0f, 120.0f, 0.01f, &g) &&
                                                     g.At(5.0f, 6.0f, &z, &n) && Near(z, 2.5f, 1e-4f));

    Rigged r = MakeRigged();
    Pose clip;
    ReadPose(r.joints.data(), kN, r.world, kSynth, 0.01f, &clip);
    const Config c = ConfigOf(ParseSwitch(true, "on"));
    Check("caps: gravity 13 and a 9 m/s cap by default", Near(c.gravity.z, -13.0f, 1e-5f) && c.maxSpeed <= 9.0f);
    const auto fastest = [](const Pose& a, const Pose& b, float dt) {
        float v = 0.0f;
        for (int k = 0; k < kRoles; ++k) v = std::fmax(v, Length(b.bone[k].p - a.bone[k].p) / dt);
        return v;
    };
    // The ground jumps 1 m up under him (a regrid): he comes out slowly, not launched.
    {
        Ragdoll rd;
        rd.Init(clip, nullptr, 0.0f, c, Ground::Flat(0.0f));
        for (int f = 0; f < 90; ++f) rd.Step(1.0f / 90.0f);
        rd.SetGround(Ground::Flat(1.0f));
        Pose a, b;
        rd.GetPose(&a);
        float worst = 0.0f, rise = 0.0f;
        for (int f = 0; f < 90; ++f) {
            rd.Step(1.0f / 90.0f);
            rd.GetPose(&b);
            worst = std::fmax(worst, fastest(a, b, 1.0f / 90.0f));
            rise = std::fmax(rise, (b.bone[kPelvis].p.z - a.bone[kPelvis].p.z) * 90.0f);
            a = b;
        }
        std::printf("blow-ups: the ground 1 m up under him: the fastest joint %.1f m/s, the pelvis rises at most %.1f m/s\n",
                    worst, rise);
        Check("push-out: a 1 m deep ground never launches him (pelvis up at most 4 m/s; 95 m/s before)", rise <= 4.0f);
        Check("push-out: no joint over the cap and a lever", worst <= 12.0f);
    }
    // A game move that snapped him 1 m between the first two poses: he starts at most 4 m/s.
    {
        Pose before = clip;
        for (int k = 0; k < kRoles; ++k) before.bone[k].p = before.bone[k].p + V3(1.0f, 0, 0);
        Ragdoll rd;
        rd.Init(clip, &before, 1.0f / 90.0f, c, Ground::Flat(0.0f));
        Pose a, b;
        rd.GetPose(&a);
        rd.Step(1.0f / 90.0f);
        rd.GetPose(&b);
        Check("init: a snap is not a 90 m/s start", fastest(a, b, 1.0f / 90.0f) < 6.0f);
    }
    // The hardest throw and blow: the cap holds, the leash keeps him near, nothing for the 6 m check.
    {
        Ragdoll rd;
        rd.Init(clip, nullptr, 0.0f, c, Ground::Flat(0.0f));
        rd.ApplyHit(clip.bone[kChest].p, V3(30, 0, 0), 12.0f);
        rd.ApplyImpulse(clip.bone[kPelvis].p, V3(20, 0, 5) * c.mass, -1, 1.0f);
        Pose a, b;
        rd.GetPose(&a);
        float worst = 0.0f, far2 = 0.0f;
        int pulls = 0;
        for (int f = 0; f < 360; ++f) {
            rd.SetTargets(clip);
            rd.Step(1.0f / 90.0f);
            if (rd.Leash(clip.bone[kPelvis].p, kLeashM, kLeashKeep)) ++pulls;
            rd.GetPose(&b);
            if (f > 0) worst = std::fmax(worst, Length(b.bone[kPelvis].p - a.bone[kPelvis].p) * 90.0f);
            for (int k = 0; k < kRoles; ++k) {
                const Vec3 d = b.bone[k].p - clip.bone[kPelvis].p;
                far2 = std::fmax(far2, Length(V3(d.x, d.y, 0)));
            }
            a = b;
        }
        std::printf("blow-ups: a 20 m/s throw: the pelvis at most %.1f m/s, every joint within %.2f m, %d leash pulls\n",
                    worst, far2, pulls);
        Check("cap: the pelvis joint never over 9.5 m/s (9 at the centre, a little turn)", worst <= 9.5f);
        Check("leash: every joint within 4.5 m of the clip (the sanity check's 6 m never met)", far2 < 4.5f && pulls > 0);
    }
}


// --- Plausible owners (2026-12-11 14:24: "meshes getting mangled"; the farthest 165 cm) ---------------
void TestPlausible() {
    Rigged r = MakeRigged();
    int8_t owner[kN];
    Owners(kParents, kN, kSynth, owner);
    std::vector<float> j = r.joints;
    const auto put = [&](int joint, int near, Vec3 off) {
        for (int i = 0; i < 3; ++i) j[joint * 16 + 12 + i] = j[near * 16 + 12 + i] + (&off.x)[i];
    };
    put(10, 14, V3(10, 0, 0));    // the skull's child sits 10 cm from the left hand: re-owned to it
    put(24, 23, V3(0, 0, 400));   // a toe 4 m over the foot, far from every role: left on the clip
    put(15, 14, V3(5, 0, 0));     // a finger near its hand: kept
    uint8_t root[kN] = {};
    root[20] = 1;                 // the right finger named as a root socket of Jin's: on the clip
    const Reowned ro = ReownImplausible(j.data(), kN, kSynth, root, owner);
    Check("plausible: a joint far from its role re-owned to the nearest", owner[10] == kHandL && ro.reowned == 1);
    Check("plausible: one far from all left on the clip", owner[24] == -1 && ro.left == 1);
    Check("plausible: a near one kept, roles keep their roles", owner[15] == kHandL && owner[9] == kHead &&
                                                                    owner[14] == kHandL);
    Check("plausible: a root socket's name on the clip", owner[20] == -1 && ro.rootLevel == 1);
    Check("plausible: the scale from pelvis to head", ro.scale >= 0.8f && ro.scale <= 1.3f);

    // The 637-joint bandit rig of 14:26: one of Jin's root sockets before the right leg's tail.
    const JinRigT jin = MakeJin();
    std::vector<int> jinOf;
    std::vector<uint64_t> his = MakeEnemy(653, &jinOf);
    int sock = -1, tail = -1;
    for (int i = 0; i < 653; ++i) {
        if (jinOf[i] == 640) sock = i;
        if (jinOf[i] == 630) tail = i;
    }
    std::rotate(his.begin() + tail, his.begin() + sock, his.begin() + sock + 1);  // the socket moved before 630
    RigMap rig{};
    uint64_t roleHash[kRoles];
    for (int k = 0; k < kRoles; ++k) roleHash[k] = JinHash(kJinRig.role[k]);
    MapByHash(his.data(), 653, roleHash, "bandit", &rig);
    const Blocks b = BlocksByName(his.data(), 653, rig, jin.hashes.data(), kJinRig.joints, kJinRig, kJinRoleLast);
    Check("blocks: a root socket before a leg's tail no longer refuses the rig", b.ok() && b.rootLevels > 0 &&
                                                                                    b.rootLevel[tail] == 1);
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
    TestBlocks();
    TestOwnersReach();
    TestThrow();
    TestFreeing();
    TestBlowUps();
    TestPlausible();
    std::printf("ragdoll_drive_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
