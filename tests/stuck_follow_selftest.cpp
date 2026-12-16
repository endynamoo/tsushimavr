// Offline checks for what sticks in a body following the bone it went into (src/game/StuckFollow.h):
// the matrix maths (the game's rows, a joint with a turn, a scale and a place), a kunai fastened to a
// joint riding it as the joint falls and turns, the bone picked for a hit (by the game's impact
// point, by the flight's line, his chest), a flying head carrying it, a cut-off part carrying it,
// and which bones a cut takes.
//   build\bin\stuck_follow_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/KunaiArc.h"
#include "game/StuckFollow.h"

namespace sf = tsv::stuck;
namespace rd = tsv::ragdoll;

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
bool Near3(const float* a, const float* b, float tolerance) {
    return Near(a[0], b[0], tolerance) && Near(a[1], b[1], tolerance) && Near(a[2], b[2], tolerance);
}

// A joint's world matrix: turned `angle` radians about the unit `axis`, scaled `scale`, at `at`.
void Joint(const float axis[3], float angle, float scale, const float at[3], float m[16]) {
    const float c = std::cos(angle), s = std::sin(angle), t = 1.0f - c;
    const float x = axis[0], y = axis[1], z = axis[2];
    // Rows: where the joint's X, Y and Z go (a turn about axis).
    const float R[3][3] = {{t * x * x + c, t * x * y + s * z, t * x * z - s * y},
                           {t * x * y - s * z, t * y * y + c, t * y * z + s * x},
                           {t * x * z + s * y, t * y * z - s * x, t * z * z + c}};
    for (int r = 0; r < 3; ++r) {
        for (int k = 0; k < 3; ++k) m[r * 4 + k] = R[r][k] * scale;
        m[r * 4 + 3] = 0.0f;
    }
    for (int k = 0; k < 3; ++k) m[12 + k] = at[k];
    m[15] = 1.0f;
}

void TestMatrices() {
    const float axis[3] = {0.267f, 0.535f, 0.802f};
    const float at[3] = {-150479.0f, -389766.0f, 2584.0f};  // a corpse's pelvis on 2026-12-16
    float m[16], inverse[16], both[16], identity[16];
    Joint(axis, 1.1f, 1.0f, at, m);
    Check("matrices: a joint is sane", sf::Sane(m));
    Check("matrices: it inverts", sf::Invert(m, inverse));
    sf::Mul(m, inverse, both);
    sf::Identity(identity);
    bool same = true;
    for (int i = 0; i < 16; ++i) same = same && Near(both[i], identity[i], 2.0e-3f);
    Check("matrices: m then its inverse is nothing", same);
    // A scaled joint (a big enemy) too.
    float big[16], bigInverse[16], p[3] = {12.0f, -4.0f, 30.0f}, there[3], back[3];
    Joint(axis, -0.4f, 1.3f, at, big);
    Check("matrices: a scaled joint inverts", sf::Invert(big, bigInverse));
    sf::Point(big, p, there);
    sf::Point(bigInverse, there, back);
    // World places near 4e5 cm: a float there is good to about 0.03 cm.
    Check("matrices: a point there and back", Near3(back, p, 0.1f));
    // Not sane: a NaN, a flat matrix, a freed read's zeros.
    float bad[16];
    std::memcpy(bad, m, sizeof(bad));
    bad[5] = NAN;
    Check("matrices: a NaN is not sane", !sf::Sane(bad));
    float zeros[16] = {};
    Check("matrices: zeros are not sane", !sf::Sane(zeros));
    std::memcpy(bad, m, sizeof(bad));
    for (int k = 0; k < 3; ++k) bad[8 + k] = bad[k];  // Z = X: flat
    Check("matrices: a flat one is not sane", !sf::Sane(bad));
    // The game's rows are made affine before use (RagdollRig.h ReadPose does the same).
    std::memcpy(bad, m, sizeof(bad));
    bad[3] = 7.0f;
    bad[15] = 0.0f;
    sf::Affine(bad);
    Check("matrices: affine", bad[3] == 0.0f && bad[15] == 1.0f && sf::Sane(bad));
}

void TestStick() {
    const float tip[3] = {100.0f, 50.0f, 130.0f}, dir[3] = {0.0f, 2.0f, 0.0f};
    float k[16];
    Check("stick: made", sf::StickMatrix(tip, dir, 0.7f, k));
    const float z[3] = {0.0f, 1.0f, 0.0f};
    Check("stick: +Z along its flight", Near3(k + 8, z, 1.0e-5f));
    float end[3];
    for (int i = 0; i < 3; ++i) end[i] = k[12 + i] + k[8 + i] * sf::kTipCm;
    Check("stick: its tip where asked", Near3(end, tip, 1.0e-3f));
    Check("stick: square", Near(sf::Dot(k, k + 8), 0.0f, 1.0e-5f) && Near(sf::Dot(k + 4, k + 8), 0.0f, 1.0e-5f) &&
                               Near(sf::Length(k), 1.0f, 1.0e-5f) && Near(sf::Length(k + 4), 1.0f, 1.0e-5f));
    float zx[3];
    sf::Cross(k + 8, k, zx);
    Check("stick: Y = Z x X", Near3(k + 4, zx, 1.0e-5f));
    const float up[3] = {0.0f, 0.0f, -1.0f};
    Check("stick: straight down too", sf::StickMatrix(tip, up, 0.0f, k) && sf::Sane(k));
    const float none[3] = {0.0f, 0.0f, 0.0f};
    Check("stick: no way, none", !sf::StickMatrix(tip, none, 0.0f, k));
}

// The heart of the fix: a kunai fastened to a joint stays on it as the joint falls and turns (the
// ragdoll's writes), its place and angle against the joint unchanged.
void TestFollow() {
    const float axis0[3] = {0.0f, 0.0f, 1.0f};
    const float standing[3] = {0.0f, 0.0f, 130.0f};
    float chest[16];
    Joint(axis0, 0.3f, 1.0f, standing, chest);
    // Stuck 12 cm in front of the chest joint, coming from in front.
    const float tip[3] = {chest[12] + 12.0f, chest[13] + 3.0f, chest[14] + 5.0f}, dir[3] = {-1.0f, 0.2f, -0.1f};
    float kunai[16], local[16], again[16];
    Check("follow: made", sf::StickMatrix(tip, dir, 1.3f, kunai));
    Check("follow: fastened", sf::Fasten(kunai, chest, local));
    Check("follow: unmoved, the same place", sf::Follow(local, chest, again) && Near3(again + 12, kunai + 12, 1.0e-3f) &&
                                                 Near3(again + 8, kunai + 8, 1.0e-4f));
    // He falls: the chest 1.1 m down and 2 m off, turned 80 degrees about a tilted axis.
    const float axis1[3] = {0.6f, 0.0f, 0.8f};
    const float fallen[3] = {200.0f, -40.0f, 22.0f};
    float down[16], now[16];
    Joint(axis1, 1.4f, 1.0f, fallen, down);
    Check("follow: follows the fallen joint", sf::Follow(local, down, now));
    // Against the joint: the kunai's place and axes in the joint's frame are as they were.
    float inverse0[16], inverse1[16], in0[16], in1[16];
    sf::Invert(chest, inverse0);
    sf::Invert(down, inverse1);
    sf::Mul(kunai, inverse0, in0);
    sf::Mul(now, inverse1, in1);
    bool same = true;
    for (int i = 0; i < 16; ++i) same = same && Near(in0[i], in1[i], 2.0e-3f);
    Check("follow: the same offset and angle on the bone", same);
    Check("follow: it went down with him", now[14] < 60.0f && sf::Apart(now + 12, down + 12) < 40.0f);
    // The old way hung it at his feet + 100 cm: a metre above the fallen chest.
    Check("follow: not in the air", std::fabs(now[14] - fallen[2]) < 30.0f);
    // A joint read wrong (a torn or freed read): not followed (the caller keeps the last place).
    float bad[16] = {};
    Check("follow: a bad joint is refused", !sf::Follow(local, bad, now));
    // A scaled joint does not scale the kunai.
    float scaled[16], s[16];
    Joint(axis1, 1.4f, 1.25f, fallen, scaled);
    Check("follow: a scaled joint, a kunai of its own size",
          sf::Follow(local, scaled, s) && Near(sf::Length(s), 1.0f, 1.0e-4f) && Near(sf::Length(s + 4), 1.0f, 1.0e-4f) &&
              Near(sf::Length(s + 8), 1.0f, 1.0e-4f));
    // The jump test: a part freed and its memory taken.
    float far[16];
    std::memcpy(far, now, sizeof(far));
    far[12] += 1000.0f;
    Check("follow: a jump of 10 m is not believed", !sf::Believable(far, now) && sf::Believable(now, now) &&
                                                        sf::Believable(far, nullptr));
}

// A man standing, his roles' joints (cm): the trunk up the Z, the arms out along Y.
sf::Bones Standing() {
    sf::Bones b;
    const float at[rd::kRoles][3] = {
        {0, 0, 100},   {0, 0, 115},   {0, 0, 135},   {0, 0, 155},   {0, 0, 165},  // pelvis .. head
        {0, 18, 150},  {0, 45, 150},  {0, 70, 150},                             // left arm
        {0, -18, 150}, {0, -45, 150}, {0, -70, 150},                            // right arm
        {0, 10, 95},   {0, 10, 50},   {0, 10, 8},                               // left leg
        {0, -10, 95},  {0, -10, 50},  {0, -10, 8},                              // right leg
    };
    for (int r = 0; r < rd::kRoles; ++r) b.Set(r, at[r]);
    return b;
}

void TestPick() {
    const sf::Bones b = Standing();
    const float onForearm[3] = {4.0f, 55.0f, 152.0f};
    Check("pick: the left forearm", sf::NearestBone(b, onForearm).role == rd::kForearmL);
    const float onChest[3] = {12.0f, 2.0f, 145.0f};
    Check("pick: the upper chest is the chest's bone", sf::NearestBone(b, onChest).role == rd::kChest);
    const float onBelly[3] = {12.0f, 0.0f, 122.0f};
    Check("pick: the belly is the abdomen's", sf::NearestBone(b, onBelly).role == rd::kAbdomen);
    const float onHead[3] = {8.0f, 0.0f, 178.0f};
    Check("pick: the skull, past the head joint", sf::NearestBone(b, onHead).role == rd::kHead);
    const float onShin[3] = {6.0f, -11.0f, 30.0f};
    Check("pick: the right shin", sf::NearestBone(b, onShin).role == rd::kShinR);

    // A flight from in front (+X toward -X) at chest height: its line picks the chest.
    // Its last place 1.5 m before him (a frame at 55 m/s is 0.6 m at 90 images a second).
    const float from[3] = {150.0f, 0.0f, 140.0f}, dir[3] = {-1.0f, 0.0f, 0.0f};
    float tip[3];
    sf::Pick pick;
    sf::TipFrom how;
    Check("tip: by the line", sf::TipFor(b, nullptr, from, dir, b.at[rd::kChest], tip, &pick, &how) &&
                                  how == sf::TipFrom::Line && pick.role == rd::kChest);
    Check("tip: short of the bone's line", Near(tip[0], sf::kAxisBackCm, 1.0e-2f) && Near(tip[2], 140.0f, 1.0e-2f));
    // It passed through him: its last place is behind him, the line still finds him.
    const float past[3] = {-120.0f, 0.0f, 140.0f};
    Check("tip: passed through, the line behind", sf::TipFor(b, nullptr, past, dir, nullptr, tip, &pick, &how) &&
                                                      how == sf::TipFrom::Line && pick.role == rd::kChest);
    // The game's impact point on his left upper arm: taken first, its tip buried along the way.
    const float impact[3] = {8.0f, 30.0f, 151.0f};
    Check("tip: by the game's impact point", sf::TipFor(b, impact, from, dir, nullptr, tip, &pick, &how) &&
                                                 how == sf::TipFrom::Impact && pick.role == rd::kUpperArmL);
    Check("tip: buried past the impact", Near(tip[0], impact[0] - sf::kBuryCm, 1.0e-3f));
    // An impact far from him (it hit the ground behind him): not taken, the line is.
    const float ground[3] = {-200.0f, 0.0f, 0.0f};
    Check("tip: a far impact is not his", sf::TipFor(b, ground, from, dir, nullptr, tip, &pick, &how) &&
                                              how == sf::TipFrom::Line);
    // A line that misses him by over kLineReachCm: his chest.
    const float wide[3] = {300.0f, 200.0f, 140.0f};
    Check("tip: a miss, his chest", sf::TipFor(b, nullptr, wide, dir, b.at[rd::kChest], tip, &pick, &how) &&
                                        how == sf::TipFrom::Chest && pick.role == rd::kChest);
    Check("tip: a miss and no chest, none", !sf::TipFor(b, nullptr, wide, dir, nullptr, tip, &pick, &how));
    // Bones not read: none.
    sf::Bones none;
    Check("tip: no bones, no line", !sf::TipFor(none, nullptr, from, dir, nullptr, tip, &pick, &how));
}

void TestParts() {
    Check("cut: the forearm takes the hand", sf::PieceTakes(rd::kForearmR, rd::kHandR));
    Check("cut: the forearm takes itself", sf::PieceTakes(rd::kForearmR, rd::kForearmR));
    Check("cut: the forearm leaves the upper arm", !sf::PieceTakes(rd::kForearmR, rd::kUpperArmR));
    Check("cut: the right arm leaves the left hand", !sf::PieceTakes(rd::kUpperArmR, rd::kHandL));
    Check("cut: the neck takes the head", sf::PieceTakes(rd::kNeck, rd::kHead));
    Check("cut: the neck leaves the chest", !sf::PieceTakes(rd::kNeck, rd::kChest));
    Check("cut: never the pelvis", !sf::PieceTakes(rd::kPelvis, rd::kHandR));
    Check("cut: nothing known", !sf::PieceTakes(-1, rd::kHandR) && !sf::PieceTakes(rd::kForearmR, -1));
    // The 650-joint rig of 2026-12-16: the right arm cut at joint 573 (its piece kind) is its forearm.
    const int16_t roles[rd::kRoles] = {2, 4, 8, 9, 14, 533, 538, 544, 568, 573, 579, 602, 603, 604, 617, 618, 619};
    Check("cut: joint 573 is the right forearm", sf::RoleOfJoint(roles, 573) == rd::kForearmR);
    Check("cut: joint 600 is no role", sf::RoleOfJoint(roles, 600) == -1 && sf::RoleOfJoint(roles, -1) == -1);

    // A cut-off forearm flies: the kunai in it rides it.
    const float axis[3] = {0.0f, 0.0f, 1.0f}, at[3] = {0.0f, -45.0f, 150.0f};
    float forearm[16], piece[16], kunai[16], local[16], inPiece[16];
    Joint(axis, 0.0f, 1.0f, at, forearm);
    std::memcpy(piece, forearm, sizeof(piece));  // the part's matrix at the cut: on his forearm
    const float tip[3] = {6.0f, -55.0f, 151.0f}, dir[3] = {-1.0f, 0.0f, 0.0f};
    sf::StickMatrix(tip, dir, 0.0f, kunai);
    sf::Fasten(kunai, forearm, local);
    float kunaiNow[16];
    sf::Follow(local, forearm, kunaiNow);
    Check("part: fastened to the part", sf::FastenToPiece(kunaiNow, piece, inPiece));
    const float axis2[3] = {1.0f, 0.0f, 0.0f}, landed[3] = {80.0f, -300.0f, 10.0f};
    float flown[16], onPart[16];
    Joint(axis2, 2.0f, 1.0f, landed, flown);
    Check("part: rides it", sf::FollowPiece(inPiece, flown, onPart));
    float inv[16], rel0[16], rel1[16];
    sf::Invert(piece, inv);
    sf::Mul(kunaiNow, inv, rel0);
    sf::Invert(flown, inv);
    sf::Mul(onPart, inv, rel1);
    bool same = true;
    for (int i = 0; i < 16; ++i) same = same && Near(rel0[i], rel1[i], 2.0e-3f);
    Check("part: its place on the part unchanged", same);
    // A part read before its matrix was set (at the world's origin): refused.
    float origin[16];
    const float zero[3] = {0.0f, 0.0f, 0.0f};
    Joint(axis, 0.0f, 1.0f, zero, origin);
    float farFromKunai[16];
    std::memcpy(farFromKunai, origin, sizeof(farFromKunai));
    farFromKunai[12] = 5000.0f;
    Check("part: a part far from it is refused", !sf::FastenToPiece(kunaiNow, farFromKunai, inPiece));
}

// A flying head (Decap.h FlightMove: x -> R x + t round the skull) carries a kunai in it.
void TestHead() {
    const float axis[3] = {0.0f, 0.0f, 1.0f};
    const float skullAt[3] = {0.0f, 0.0f, 165.0f};
    float skull[16];
    Joint(axis, 0.0f, 1.0f, skullAt, skull);
    // In his face: 9 cm in front of the skull joint.
    const float tip[3] = {9.0f, 1.0f, 170.0f}, dir[3] = {-1.0f, 0.0f, 0.0f};
    float kunai[16], local[16];
    sf::StickMatrix(tip, dir, 0.5f, kunai);
    Check("head: fastened to the skull", sf::Fasten(kunai, skull, local));
    // The flight: turned 90 degrees about Y round the skull, the skull 2 m off and down.
    const float c = 0.0f, s = 1.0f;  // cos, sin of 90 degrees
    const float R[9] = {c, 0.0f, s, 0.0f, 1.0f, 0.0f, -s, 0.0f, c};
    const float pos[3] = {200.0f, 50.0f, 20.0f};
    float t[3];
    for (int i = 0; i < 3; ++i) {
        t[i] = pos[i] - (R[i * 3] * skullAt[0] + R[i * 3 + 1] * skullAt[1] + R[i * 3 + 2] * skullAt[2]);
    }
    float move[16];
    sf::MoveMatrix(R, t, move);
    // MoveMatrix is Decap.h's move: a point goes to R x + t.
    const float x[3] = {3.0f, -7.0f, 160.0f};
    float moved[3], want[3];
    sf::Point(move, x, moved);
    for (int i = 0; i < 3; ++i) want[i] = R[i * 3] * x[0] + R[i * 3 + 1] * x[1] + R[i * 3 + 2] * x[2] + t[i];
    Check("head: the move matrix is R x + t", Near3(moved, want, 1.0e-3f));
    // His body (and so his skull joint, his skeleton untouched) fell elsewhere meanwhile.
    const float axis2[3] = {1.0f, 0.0f, 0.0f}, bodyAt[3] = {-60.0f, 30.0f, 25.0f};
    float skullNow[16], out[16];
    Joint(axis2, 1.2f, 1.0f, bodyAt, skullNow);
    Check("head: follows the flying head", sf::FollowHead(local, skullNow, skullNow, skull, move, out));
    float tipNow[3], tipWant[3];
    for (int i = 0; i < 3; ++i) tipNow[i] = out[12 + i] + out[8 + i] * sf::kTipCm;
    sf::Point(move, tip, tipWant);
    Check("head: its tip where the head took it", Near3(tipNow, tipWant, 1.0e-2f));
    Check("head: not where his body is", sf::Apart(tipNow, bodyAt) > 100.0f);
    // A joint of his head other than the skull: kept against the skull as his body has them.
    float jointNow[16], local2[16], out2[16];
    float offset[16];
    sf::Identity(offset);
    offset[12] = 4.0f;
    offset[14] = 6.0f;
    sf::Mul(offset, skullNow, jointNow);  // 4 cm forward, 6 cm up of his skull, on his body now
    float jointAtCut[16];
    sf::Mul(offset, skull, jointAtCut);
    sf::Fasten(kunai, jointAtCut, local2);
    Check("head: by another head joint", sf::FollowHead(local2, jointNow, skullNow, skull, move, out2) &&
                                             Near3(out2 + 12, out + 12, 1.0e-2f));
}

void TestField() {
    namespace ka = tsv::kunai;
    ka::Field f;
    const float at[3] = {1.0f, 2.0f, 3.0f};
    sf::Hold h;
    h.ok = true;
    h.joint = 8;
    h.role = static_cast<int8_t>(rd::kChest);
    const uint32_t id = f.AddOnBody(0x1234, at, h);
    ka::Lying* k = f.Find(id);
    Check("field: the hold kept", k && k->onBody && k->hold.ok && k->hold.joint == 8 && k->hold.role == rd::kChest);
    const uint32_t ground = f.AddGround(at);
    Check("field: a ground one holds nothing", f.Find(ground) && !f.Find(ground)->hold.ok);
    f.Remove(0);
    Check("field: found by id only while there", !f.Find(id));
    sf::Tally t;
    t.Add(sf::On::Bone);
    t.Add(sf::On::Bone);
    t.Add(sf::On::Piece);
    t.Add(sf::On::Last);
    Check("tally: counted", t.bone == 2 && t.piece == 1 && t.last == 1 && t.Images() == 4);
    Check("names", std::strcmp(sf::OnName(sf::On::Head), "his flying head") == 0 &&
                       std::strcmp(sf::TipFromName(sf::TipFrom::Impact), "the game's impact point") == 0);
}

}  // namespace

int main() {
    TestMatrices();
    TestStick();
    TestFollow();
    TestPick();
    TestParts();
    TestHead();
    TestField();
    std::printf("stuck_follow_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
