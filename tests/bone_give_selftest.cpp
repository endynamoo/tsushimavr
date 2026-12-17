// Offline checks for the give (src/game/BoneGive.h, docs/HIT-REACTIONS.md): the enemy's struck bone goes
// with the blow and comes back.
// 1. Whose joint is it: the stretches and places (no names), and the sockets his things hang on.
// 2. Each zone: the struck bone moves along the blow, about as far as asked, and its neighbours less.
// 3. The bones keep their length, the feet do not move by a bit, nothing accumulates, it ends at 0.
// 4. A brute gives less, a blow on a guard moves the arm that holds it, a stack stays in its cap.
//
//   build\bin\bone_give_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "game/BoneGive.h"

using namespace tsv::bonegive;
namespace hr = tsv::hitreact;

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

// A man on guard, facing +X, +Y his left, z up (cm), on a 60-joint rig in the enemies' order: 0 the root,
// 2 pelvis, 4 abdomen, 8 chest, 9 neck, 14 head .. 20 his face, 21 the left collar bone, 22 to 30 the left
// arm, 31 the right collar bone, 32 to 40 the right arm, 41 to 46 and 47 to 52 the legs, then his sockets.
constexpr int kCount = 60;
constexpr int16_t kRoleAt[kRoles] = {2, 4, 8, 9, 14, 22, 25, 28, 32, 35, 38, 41, 42, 43, 47, 48, 49};
struct Man {
    std::vector<float> joints = std::vector<float>(kCount * 16);
    RigMap rig{};
    int8_t owner[tsv::ragdoll::kMostRigJoints] = {};
    uint8_t stray[kCount] = {};
    Vec3 pose[kRoles];
    void Put(int j, float x, float y, float z) {
        float* m = joints.data() + j * 16;
        std::memset(m, 0, 64);
        m[0] = m[5] = m[10] = m[15] = 1.0f;
        m[12] = x;
        m[13] = y;
        m[14] = z;
    }
};
Man Make(const int* carried = nullptr, int carriedCount = 0) {
    Man m;
    m.rig.joints = kCount;
    for (int r = 0; r < kRoles; ++r) m.rig.role[r] = kRoleAt[r];
    for (int j = 0; j < kCount; ++j) m.Put(j, 0, 0, 0);
    m.Put(1, 0, 0, 95); m.Put(2, 0, 0, 98); m.Put(3, 0, 0, 100); m.Put(4, 0, 0, 104);
    for (int j = 5; j < 8; ++j) m.Put(j, 0, 0, 104.0f + 6.0f * (j - 4));
    m.Put(8, 0, 0, 128);
    m.Put(9, 2, 0, 150);
    for (int j = 10; j < 14; ++j) m.Put(j, 2, 0, 150.0f + 2.5f * (j - 9));
    m.Put(14, 3, 0, 162);
    for (int j = 15; j <= 20; ++j) m.Put(j, 10, (j - 17) * 3.0f, 166);
    const float side[2] = {1.0f, -1.0f};
    for (int a = 0; a < 2; ++a) {
        const int s = a * 10;
        m.Put(21 + s, 0, side[a] * 6, 146);
        m.Put(22 + s, 0, side[a] * 18, 146);
        m.Put(23 + s, 8, side[a] * 21, 135); m.Put(24 + s, 12, side[a] * 23, 128);
        m.Put(25 + s, 16, side[a] * 24, 121);
        m.Put(26 + s, 24, side[a] * 21, 122); m.Put(27 + s, 32, side[a] * 18, 124);
        m.Put(28 + s, 38, side[a] * 15, 126);
        m.Put(29 + s, 44, side[a] * 14, 127); m.Put(30 + s, 48, side[a] * 14, 128);
    }
    for (int l = 0; l < 2; ++l) {
        const int s = l * 6;
        m.Put(41 + s, 0, side[l] * 10, 94);
        m.Put(42 + s, 8, side[l] * 12, 54);
        m.Put(43 + s, 0, side[l] * 14, 13);
        m.Put(44 + s, 14, side[l] * 14, 4);              // his toes
        m.Put(45 + s, 4, side[l] * 11, 74);              // the thigh's twist
        m.Put(46 + s, 4, side[l] * 13, 32);              // the shin's
    }
    m.Put(53, 40, -15, 126);  // the sword's socket, in his right hand
    m.Put(54, 34, 17, 125);   // the shield's, on his left forearm
    m.Put(55, 2, 16, 96);     // a scabbard's, at his hip
    m.Put(56, 0, 0, 0);       // the ground's
    for (int j = 57; j < kCount; ++j) m.Put(j, 0, 0, 260);
    for (int j = 53; j < kCount; ++j) m.stray[j] = 1;
    for (int r = 0; r < kRoles; ++r) m.pose[r] = PlaceOf(m.joints.data(), m.rig.role[r]);
    OwnersByPlace(m.joints.data(), kCount, m.rig, m.owner);
    OwnSockets(m.joints.data(), kCount, m.rig, m.stray, carried, carriedCount, m.owner);
    return m;
}

const Vec3 kUp = V3(0, 0, 1);

Impulse Hit(const Man& m, Kind kind, Vec3 at, Vec3 way, float cm) {
    Impulse i;
    i.used = true;
    i.kind = kind;
    i.cm = cm;
    Aim(&i, m.pose, at, Unit(way), kUp);
    return i;
}

struct After {
    std::vector<float> joints;
    bool wrote = false;
    float most = 0.0f;
    Vec3 At(int j) const { return PlaceOf(joints.data(), j); }
};
After Pose(const Man& m, const hr::Settings& s, Impulse* imps, int n, float age) {
    After a;
    a.joints = m.joints;
    for (int i = 0; i < n; ++i) imps[i].age = age;
    Move moves[kRoles];
    int which = -1;
    a.wrote = MovesOf(imps, n, s, m.pose, kUp, moves, nullptr) &&
              Apply(a.joints.data(), kCount, m.owner, moves, &a.most, &which);
    return a;
}
// Where the struck point goes: with the role that owns it.
Vec3 PointMove(const Man& m, const hr::Settings& s, Impulse* imp, int role, Vec3 at, float age) {
    imp->age = age;
    Move moves[kRoles];
    MovesOf(imp, 1, s, m.pose, kUp, moves, nullptr);
    return Turned(at, moves[role].r) + moves[role].t - at;
}
bool Same(const Man& m, const After& a, int j) {
    return std::memcmp(m.joints.data() + j * 16, a.joints.data() + j * 16, 64) == 0;
}

void TestOwners() {
    const Man m = Make();
    const struct { int joint, role; const char* what; } want[] = {
        {5, kAbdomen, "the spine"}, {17, kHead, "his face"}, {12, kNeck, "the neck"}, {21, kChest, "the left collar bone"},
        {31, kChest, "the right collar bone"}, {23, kUpperArmL, "the upper arm's twist"}, {26, kForearmL, "the forearm's"},
        {30, kHandL, "a finger"}, {40, kHandR, "the other hand's"}, {45, kThighL, "the thigh's twist"},
        {46, kShinL, "the shin's"}, {44, kFootL, "the toes"}, {50, kFootR, "the right toes"},
        {53, kHandR, "his sword's socket goes with that hand"}, {56, kFootL, "the ground's with a foot, which never moves"}, {57, -1, "one far off too"},
    };
    for (const auto& w : want) {
        char name[96];
        std::snprintf(name, sizeof(name), "owner: %s (%d, got %d)", w.what, w.role, m.owner[w.joint]);
        Check(name, m.owner[w.joint] == w.role);
    }
    Check("owner: the shield's socket with the arm that holds it", m.owner[54] == kForearmL || m.owner[54] == kHandL);
    Check("owner: the scabbard's with his body", m.owner[55] >= 0 && (kTrunk | kLegL) >> m.owner[55] & 1u);
    Check("owner: the root with nobody", m.owner[0] == -1);
    // A thing hung on a joint that the names gave to a leg.
    Man c = Make();
    c.owner[53] = kThighR;
    const int carried[] = {53};
    c.stray[53] = 0;
    OwnSockets(c.joints.data(), kCount, c.rig, c.stray, carried, 1, c.owner);
    Check("owner: what he carries goes with his hand", c.owner[53] == kHandR);
    int bad = -1;
    float cm = 0.0f;
    Check("pose: a body's", CheckPose(m.pose, &bad, &cm));
    Vec3 broken[kRoles];
    std::memcpy(broken, m.pose, sizeof(broken));
    broken[kForearmL] = V3(200, 0, 0);
    Check("pose: an arm 2 m long is not", !CheckPose(broken, &bad, &cm));
    broken[kForearmL] = V3(NAN, 0, 0);
    Check("pose: nor a NaN", !CheckPose(broken, &bad, &cm));
}

void TestZones() {
    const Man m = Make();
    const hr::Settings s;
    const Vec3 back = V3(-1, 0, 0);
    const struct {
        const char* name;
        Kind kind;
        Vec3 at, way;
        Zone zone;
        int role;          // moves with the blow
        int less;          // moves too, but less (-1 none)
        float from, to;    // of the 10 cm asked
    } hits[] = {
        {"a punch in the face", Kind::Punch, {12, 0, 166}, back, Zone::Head, kHead, kChest, 5, 13},
        {"a slap across the head", Kind::Slice, {6, 8, 166}, {0, -1, 0}, Zone::Head, kHead, kChest, 4, 13},
        {"a cut on the chest", Kind::Slice, {15, 4, 140}, {-0.6f, 0.8f, 0}, Zone::Chest, kChest, kAbdomen, 3, 13},
        {"a thrust in the belly", Kind::Thrust, {14, 0, 112}, back, Zone::Belly, kAbdomen, -1, 3, 12},
        {"a cut on the left shoulder", Kind::Slice, {6, 20, 148}, back, Zone::Shoulder, kChest, kAbdomen, 2, 13},
        {"a cut on the right forearm", Kind::Slice, {27, -20, 124}, {0, 1, 0}, Zone::Arm, kForearmR, kChest, 4, 13},
        {"his guard's shield, wide of his arm", Kind::Guard, {46, 34, 130}, back, Zone::Arm, kForearmL, kChest, 3, 13},
        {"a cut on the knee from the side", Kind::Slice, {8, 18, 56}, {0, -1, 0}, Zone::Leg, kShinL, -1, 3, 13},
    };
    for (const auto& h : hits) {
        Impulse i = Hit(m, h.kind, h.at, h.way, 10.0f);
        char name[160];
        std::snprintf(name, sizeof(name), "%s: the %s (got the %s, his %s)", h.name, ZoneName(h.zone), ZoneName(i.zone),
                      i.struck >= 0 ? tsv::ragdoll::kRoleNames[i.struck] : "none");
        Check(name, i.zone == h.zone);
        const float peak = 0.14f * s.back;
        const Vec3 go = PointMove(m, s, &i, h.role, h.at, peak);
        const float along = Dot(go, Unit(h.way));
        std::snprintf(name, sizeof(name), "%s: goes %.1f cm along the blow (%.1f in all)", h.name, along, Length(go));
        Check(name, along >= h.from && along <= h.to);
        if (h.less >= 0) {
            const Vec3 other = PointMove(m, s, &i, h.less, m.pose[h.less] + V3(0, 0, 8), peak);
            Check(name, Length(other) < Length(go));
        }
        // In time: no pop, the feet still, the ends exact, both eyes the same.
        const After start = Pose(m, s, &i, 1, 0.0f), mid = Pose(m, s, &i, 1, peak), again = Pose(m, s, &i, 1, peak),
                    end = Pose(m, s, &i, 1, s.back * kLongestBack);
        std::snprintf(name, sizeof(name), "%s: nothing at the start, all back at the end", h.name);
        Check(name, start.joints == m.joints && end.joints == m.joints && Over(i, s));
        std::snprintf(name, sizeof(name), "%s: the same for both eyes", h.name);
        Check(name, mid.joints == again.joints && mid.wrote);
        bool feet = true, lengths = true;
        float worst = 0.0f;
        for (float age = 0.0f; age < s.back * kLongestBack; age += 0.005f) {
            const After a = Pose(m, s, &i, 1, age);
            for (const int j : {0, 43, 44, 49, 50, 56}) feet = feet && Same(m, a, j);
            for (const Bone& b : kBones) {
                if (b.to < 0 || b.role == kPelvis) continue;  // the belly slides on the hips a little
                const float was = Length(m.pose[b.to] - m.pose[b.role]);
                const float now = Length(a.At(m.rig.role[b.to]) - a.At(m.rig.role[b.role]));
                worst = std::fmax(worst, std::fabs(now - was));
            }
            lengths = lengths && worst < 0.05f;
        }
        std::snprintf(name, sizeof(name), "%s: the feet stay to the bit", h.name);
        Check(name, feet);
        std::snprintf(name, sizeof(name), "%s: his bones keep their length (%.3f cm off)", h.name, worst);
        Check(name, lengths);
    }
    // What he holds goes with the arm, and the other arm only with the chest.
    Impulse g = Hit(m, Kind::Guard, V3(46, 34, 130), back, 10.0f);
    const After a = Pose(m, s, &g, 1, 0.14f * s.back);
    const float shield = Length(a.At(54) - PlaceOf(m.joints.data(), 54)), sword = Length(a.At(53) - PlaceOf(m.joints.data(), 53));
    Check("guard: the shield's joint is knocked back with the arm", shield > 3.0f && shield > 2.0f * sword);
    Impulse k = Hit(m, Kind::Slice, V3(13, 12, 56), V3(-1, 0, -1), 10.0f);
    const After leg = Pose(m, s, &k, 1, 0.14f * s.back);
    Check("leg: his hips drop", leg.At(2).z < 98.0f - 2.0f);
    Check("leg: struck from the front it buckles, never backward", leg.At(42).x > m.pose[kShinL].x);
    Impulse f = Hit(m, Kind::Punch, V3(40, -15, 126), V3(0.2f, 0.9f, 0.3f), 10.0f);
    const After hand = Pose(m, s, &f, 1, 0.14f * s.back);
    Check("arm: the hand goes with the blow", Length(hand.At(38) - m.pose[kHandR]) > 7.0f);
    Check("arm: the other stays", Length(hand.At(28) - m.pose[kHandL]) < 3.0f);
    Check("leg: both knees bend", Length(leg.At(42) - m.pose[kShinL]) > 1.0f && Length(leg.At(48) - m.pose[kShinR]) > 0.5f);
}

void TestSizes() {
    hr::Settings s;
    Check("a tap: nothing", PushOf(s, 100.0f, 1.0f, 1.0f, false) == 0.0f);
    Check("10 cm at strength 1", std::fabs(PushOf(s, s.knee, 1.0f, 1.0f, false) - 10.0f) < 1e-3f);
    Check("harder goes further", PushOf(s, 1200.0f, 1.2f, 1.0f, false) > PushOf(s, 700.0f, 0.8f, 1.0f, false));
    const float brute = hr::SizeFor("HeavyShieldman", 0, s.brute);
    Check("a brute gives less", PushOf(s, 800.0f, 1.0f, brute, false) < 0.65f * PushOf(s, 800.0f, 1.0f, 1.0f, false));
    Check("never over push_max", PushOf(s, 9000.0f, 1.5f, 0.5f, false) == s.pushMost);
    // Three at once, hard, and the pose still holds.
    const Man m = Make();
    Impulse three[3];
    for (Impulse& i : three) i = Hit(m, Kind::Punch, V3(12, 0, 166), V3(-1, 0, 0), 16.0f);
    Said said;
    for (Impulse& i : three) i.age = 0.14f * s.back;
    Move moves[kRoles];
    MovesOf(three, 3, s, m.pose, kUp, moves, &said);
    bool capped = true;
    for (int r = 0; r < kRoles; ++r) capped = capped && said.deg[r] <= kStackCap * kMostDeg[r] + 1e-3f;
    Check("a stack stays in its cap", capped && said.deg[kHead] > 20.0f);
    const After a = Pose(m, s, three, 3, 0.14f * s.back);
    Check("and is written", a.wrote && a.most < kMostMoveCm);
    // A bad pose is never written.
    Man nan = Make();
    nan.joints[17 * 16 + 12] = NAN;
    Impulse i = Hit(nan, Kind::Punch, V3(12, 0, 166), V3(-1, 0, 0), 10.0f);
    Check("NaN: not written", !Pose(nan, s, &i, 1, 0.05f).wrote);
    // The way: a slice goes with its edge, not along its steel.
    const float move[3] = {600, 0, 600}, blade[3] = {0, 0, 1};
    float way[3];
    Check("way: a slice drags with the edge", WayOf(Kind::Slice, move, blade, way) && way[0] > 0.9f);
    Check("way: a thrust goes as it moves", WayOf(Kind::Thrust, move, blade, way) && std::fabs(way[0] - way[2]) < 1e-5f);
    const float still[3] = {};
    Check("way: none without a motion", !WayOf(Kind::Punch, still, blade, way));
}

}  // namespace

int main() {
    TestOwners();
    TestZones();
    TestSizes();
    std::printf("bone_give_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
