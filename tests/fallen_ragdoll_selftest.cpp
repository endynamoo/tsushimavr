// Offline checks for the fallen samurai's ragdoll (src/game/FallenRagdoll.h, docs/SPIRIT-CREATOR.md 6.3): a
// skeleton with Jin's joint numbers and his main joints' rest places (the rest of the 655 at the root) settled
// on flat ground, a 15-degree slope and a step: every bone on or over the ground and the body resting (not
// floating), lying low; the bones' lengths kept; the same seed the same body; the ground's grid made whole
// from missing rays; the skin of every joint rigid and on its bone.
//   build\bin\fallen_ragdoll_selftest.exe

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "game/FallenRagdoll.h"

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

namespace fr = tsv::fallen;
namespace hb = tsv::herobody;

// Jin's main joints' rest places (the model's: forward x, left y, up z; read from /hero.xpps) and parents.
struct J {
    int joint, parent;
    float at[3];
};
constexpr J kJin[] = {
    {3, 0, {4.1f, 0, 100.7f}},       {7, 3, {2.7f, 0, 118.6f}},       {10, 7, {-0.3f, 0, 131.1f}},
    {12, 10, {0.3f, 0, 152.8f}},     {17, 12, {3.3f, 0, 164.8f}},     {498, 10, {2.3f, 5.4f, 148.2f}},
    {499, 498, {-1.6f, 18.2f, 147}}, {505, 499, {-4.1f, 47.3f, 147}}, {513, 505, {-1.9f, 71.2f, 147.1f}},
    {521, 513, {-0.2f, 74.1f, 147.9f}}, {545, 10, {2.3f, -5.4f, 148.2f}}, {546, 545, {-1.6f, -18.2f, 147}},
    {553, 546, {-4.1f, -47.3f, 147}}, {561, 553, {-1.9f, -71.2f, 147.1f}}, {569, 561, {-0.2f, -74.1f, 147.9f}},
    {595, 3, {2.5f, 9.9f, 89.6f}},   {596, 595, {2.9f, 12.4f, 49.5f}}, {597, 596, {-2.9f, 15.1f, 9.0f}},
    {598, 597, {11.6f, 15.9f, 2.7f}}, {616, 3, {2.5f, -9.9f, 89.6f}}, {617, 616, {2.9f, -12.4f, 49.5f}},
    {618, 617, {-2.9f, -15.1f, 9.0f}}, {619, 618, {11.6f, -15.9f, 2.7f}},
};

std::vector<hb::Joint> Skeleton() {
    std::vector<hb::Joint> joints(655);
    for (size_t j = 1; j < joints.size(); ++j) joints[j].parent = 0;
    float world[655][3] = {};
    for (const J& k : kJin) {
        std::memcpy(world[k.joint], k.at, sizeof(k.at));
        joints[k.joint].parent = k.parent;
        for (int c = 0; c < 3; ++c) joints[k.joint].pos[c] = k.at[c] - world[k.parent][c];
    }
    // A finger under the hand, a helper under the spine, a blended shoulder helper under the chest.
    joints[522].parent = 521;
    joints[522].pos[1] = 3.0f;
    joints[8].parent = 7;
    joints[8].pos[2] = 14.0f;
    joints[539].parent = 10;
    joints[539].pos[1] = 19.0f;
    joints[539].pos[2] = 12.0f;
    return joints;
}

fr::Field Grid(float x0, float y0, float step, int nx, int ny, float (*h)(float, float)) {
    fr::Field f;
    f.nx = nx;
    f.ny = ny;
    f.x0 = x0;
    f.y0 = y0;
    f.dx = f.dy = step;
    f.h.resize(static_cast<size_t>(nx) * ny);
    f.has.assign(f.h.size(), 1);
    for (int k = 0; k < nx * ny; ++k) {
        float x, y;
        fr::Spot(f, k, &x, &y);
        f.h[k] = h(x, y);
    }
    return f;
}

float Flat(float, float) { return 0.0f; }
float Slope15(float x, float y) { return std::tan(15.0f * 3.14159265f / 180.0f) * (0.8f * x + 0.6f * y); }
float StepUp(float x, float) { return x > 10.0f ? 12.0f : 0.0f; }

struct Summary {
    bool ok = false;
    float lowest = 0.0f;   // the lowest point's gap to the ground (its radius taken off)
    float highest = 0.0f;  // the highest point's top over the ground
    int touching = 0;      // points within 1.5 cm of the ground
    float worstStick = 0.0f;
    float middle[2] = {};
};

Summary Look(const char* name, const fr::Field& f, uint32_t seed, fr::Result* r) {
    const std::vector<hb::Joint> joints = Skeleton();
    const std::vector<hb::M4> rest = hb::RestPose(joints);
    const std::vector<hb::M4> dead = hb::DeadPose(joints, rest);
    const auto t0 = std::chrono::steady_clock::now();
    Summary s;
    s.ok = fr::Settle(joints, rest, dead, f, seed, r);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    if (!s.ok) {
        std::printf("  %s: NOT settled (%s)\n", name, r->why);
        return s;
    }
    s.lowest = 1e30f;
    s.highest = -1e30f;
    for (int i = 0; i < fr::kPoints; ++i) {
        const float g = f.At(r->p[i].x, r->p[i].y);
        const float gap = r->p[i].z - fr::kPointDefs[i].radius - g;
        s.lowest = std::min(s.lowest, gap);
        s.highest = std::max(s.highest, r->p[i].z + fr::kPointDefs[i].radius - g);
        s.touching += gap < 1.5f;
    }
    // The bones' lengths: the limbs' sticks and the rigid sets' joints to their anchors.
    std::vector<hb::M4> restM = rest;
    for (const auto& l : fr::kLimbSticks) {
        const fr::PointDef &a = fr::kPointDefs[l[0]], &b = fr::kPointDefs[l[1]];
        const float restLen = std::sqrt(std::pow(restM[a.joint].m[0][3] - restM[b.joint].m[0][3], 2.0f) +
                                        std::pow(restM[a.joint].m[1][3] - restM[b.joint].m[1][3], 2.0f) +
                                        std::pow(restM[a.joint].m[2][3] - restM[b.joint].m[2][3], 2.0f));
        const float now = fr::Len(r->p[l[0]] - r->p[l[1]]);
        s.worstStick = std::max(s.worstStick, std::fabs(now - restLen) / restLen);
    }
    s.middle[0] = 0.5f * (r->lo[0] + r->hi[0]);
    s.middle[1] = 0.5f * (r->lo[1] + r->hi[1]);
    std::printf("  %s (seed %u): settled in %d steps (%.1f ms), on its %s, hips %.0f cm over the ground, lowest gap "
                "%.2f cm, top %.0f cm, %d points touching, worst bone %.3f%%, middle (%.0f, %.0f), footprint "
                "%.0f x %.0f cm\n",
                name, seed, r->steps, ms, fr::LyingName(r->lying), r->hipsAbove, s.lowest, s.highest, s.touching,
                s.worstStick * 100.0f, s.middle[0], s.middle[1], r->hi[0] - r->lo[0], r->hi[1] - r->lo[1]);
    return s;
}

void TestFlat() {
    fr::Result r;
    const fr::Field f = Grid(-200, -200, 50, 9, 9, Flat);
    const Summary s = Look("flat", f, 7, &r);
    Check("flat: settled", s.ok && r.steps > 0 && r.steps <= fr::kMostSteps + fr::kMostRestSteps);
    Check("flat: every bone on or over the ground", s.ok && s.lowest > -0.6f);
    Check("flat: resting on it (not floating)", s.ok && s.touching >= 4);
    Check("flat: lying low (the hips, spine and chest under 30 cm)",
          s.ok && r.p[fr::kHips].z < 30.0f && r.p[fr::kSpine].z < 30.0f && r.p[fr::kChest].z < 30.0f);
    Check("flat: the hips low", s.ok && r.hipsAbove < 30.0f);
    Check("flat: the bones keep their lengths (1%)", s.ok && s.worstStick < 0.01f);
    Check("flat: its middle at the place (within 35 cm)", s.ok && std::fabs(s.middle[0]) < 35.0f && std::fabs(s.middle[1]) < 35.0f);
    Check("flat: every joint's skin", s.ok && r.skin.size() == 655);
    // Each skin is a turn (its columns unit and square) and carries its joint to its point.
    bool rigid = true;
    for (const hb::M4& m : r.skin) {
        for (int c = 0; c < 3; ++c) {
            const float l = std::sqrt(m.m[0][c] * m.m[0][c] + m.m[1][c] * m.m[1][c] + m.m[2][c] * m.m[2][c]);
            rigid = rigid && std::fabs(l - 1.0f) < 1.0e-3f;
        }
        const float d01 = m.m[0][0] * m.m[0][1] + m.m[1][0] * m.m[1][1] + m.m[2][0] * m.m[2][1];
        rigid = rigid && std::fabs(d01) < 1.0e-3f;
    }
    Check("flat: every joint's skin is rigid", s.ok && rigid);
    const std::vector<hb::Joint> joints = Skeleton();
    const std::vector<hb::M4> rest = hb::RestPose(joints);
    bool onPoints = true;
    for (int i = 0; i < fr::kPoints && s.ok; ++i) {
        const fr::PointDef& p = fr::kPointDefs[i];
        if (p.off[0] != 0.0f || p.off[1] != 0.0f || p.off[2] != 0.0f) continue;
        float at[3] = {rest[p.joint].m[0][3], rest[p.joint].m[1][3], rest[p.joint].m[2][3]}, out[3];
        hb::Apply(r.skin[p.joint], at, 1.0f, out);
        const float d = std::sqrt(std::pow(out[0] - r.p[i].x, 2.0f) + std::pow(out[1] - r.p[i].y, 2.0f) +
                                  std::pow(out[2] - r.p[i].z, 2.0f));
        // A blended joint (the neck's) lies between its two bones' places: near.
        if (d > (p.joint == 12 ? 3.0f : 0.05f)) {
            onPoints = false;
            std::printf("  joint %d is %.2f cm from its point\n", p.joint, d);
        }
    }
    Check("flat: each simulated joint's skin carries it to its point", onPoints);
    if (!s.ok) return;
    // A finger follows its hand rigidly.
    float fin[3] = {rest[522].m[0][3], rest[522].m[1][3], rest[522].m[2][3]}, out[3];
    hb::Apply(r.skin[522], fin, 1.0f, out);
    const float fd = std::sqrt(std::pow(out[0] - r.p[fr::kLHand].x, 2.0f) + std::pow(out[1] - r.p[fr::kLHand].y, 2.0f) +
                               std::pow(out[2] - r.p[fr::kLHand].z, 2.0f));
    Check("flat: a finger stays 3 cm from its hand", s.ok && std::fabs(fd - 3.0f) < 0.05f);
    // The skin for SkinMesh: laying it down gives the body's frame again.
    const std::vector<hb::M4> forMesh = fr::ForSkinMesh(r.skin);
    float pm[3], laid[3], direct[3];
    hb::Apply(forMesh[17], fin, 1.0f, pm);
    hb::Lay(pm, laid);
    hb::Apply(r.skin[17], fin, 1.0f, direct);
    Check("flat: the skin for SkinMesh undoes its laying", std::fabs(laid[0] - direct[0]) < 1e-3f &&
                                                             std::fabs(laid[1] - direct[1]) < 1e-3f &&
                                                             std::fabs(laid[2] - direct[2]) < 1e-3f);
}

void TestSlopeAndStep() {
    fr::Result r;
    const fr::Field slope = Grid(-200, -200, 25, 17, 17, Slope15);
    const Summary s = Look("slope 15 deg", slope, 11, &r);
    Check("slope: settled", s.ok);
    Check("slope: every bone on or over the ground", s.ok && s.lowest > -0.6f);
    Check("slope: resting on it (not floating)", s.ok && s.touching >= 4);
    Check("slope: lying low (its top under 60 cm over the ground)", s.ok && s.highest < 60.0f);
    Check("slope: the bones keep their lengths", s.ok && s.worstStick < 0.01f);
    Check("slope: the grid's slope read back", std::fabs(fr::SlopeDegrees(slope) - 15.0f) < 0.5f);
    const fr::Field step = Grid(-200, -200, 4, 101, 101, StepUp);
    const Summary t = Look("a 12 cm step", step, 5, &r);
    Check("step: settled", t.ok);
    Check("step: every bone on or over the ground", t.ok && t.lowest > -0.6f);
    Check("step: resting on it (not floating)", t.ok && t.touching >= 4);
    Check("step: the bones keep their lengths", t.ok && t.worstStick < 0.01f);
}

void TestSeeds() {
    const fr::Field f = Grid(-200, -200, 50, 9, 9, Flat);
    fr::Result a, b, c;
    Look("flat again", f, 7, &a);
    Look("flat, the same seed", f, 7, &b);
    bool same = a.ok && b.ok;
    for (int i = 0; i < fr::kPoints && same; ++i) {
        same = std::memcmp(&a.p[i], &b.p[i], sizeof(a.p[i])) == 0;
    }
    Check("seed: the same seed, the same body", same);
    Look("flat, another seed", f, 12345, &c);
    bool differs = false;
    for (int i = 0; i < fr::kPoints && c.ok; ++i) differs = differs || fr::Len(a.p[i] - c.p[i]) > 1.0f;
    Check("seed: another seed, another body", c.ok && differs);
    // Many seeds: all settle, on the ground; how they lie.
    int ok = 0, lying[3] = {}, worst = 0, tries = 0;
    float lowest = 1e30f, highest = 0.0f, trunks = 0.0f;
    for (uint32_t seed = 1; seed <= 40; ++seed) {
        fr::Result r;
        const std::vector<hb::Joint> joints = Skeleton();
        const std::vector<hb::M4> rest = hb::RestPose(joints);
        if (!fr::Settle(joints, rest, hb::DeadPose(joints, rest), f, seed * 2654435761u, &r)) {
            std::printf("  seed %u: NOT settled (%s)\n", seed, r.why);
            continue;
        }
        ++ok;
        ++lying[r.lying];
        worst = std::max(worst, r.steps);
        float top = 0.0f, trunk = 0.0f;
        int topAt = 0;
        for (const int t : {fr::kHips, fr::kSpine, fr::kChest}) trunk = std::max(trunk, r.p[t].z);
        for (int i = 0; i < fr::kPoints; ++i) {
            lowest = std::min(lowest, r.p[i].z - fr::kPointDefs[i].radius);
            if (r.p[i].z + fr::kPointDefs[i].radius > top) {
                top = r.p[i].z + fr::kPointDefs[i].radius;
                topAt = i;
            }
        }
        highest = std::max(highest, top);
        trunks = std::max(trunks, trunk);
        tries = std::max(tries, r.tries);
        if (top > 50.0f) std::printf("  seed %u: on its %s, its top %.0f cm (point %d)\n", seed, fr::LyingName(r.lying), top, topAt);
    }
    std::printf("  40 seeds: %d settled (on the back %d, side %d, front %d), most steps %d, most falls %d, lowest %.2f cm, "
                "the trunk's joints at most %.0f cm up, top %.0f cm\n",
                ok, lying[0], lying[1], lying[2], worst, tries, lowest, trunks, highest);
    Check("seeds: all 40 settle", ok == 40);
    Check("seeds: none under the ground", lowest > -0.6f);
    Check("seeds: the trunk lies (hips, spine, chest under 30 cm)", trunks < 30.0f);
    Check("seeds: nothing stands up (every point's top under 75 cm)", highest < 75.0f);
    Check("seeds: mostly on the back", lying[fr::kOnBack] >= 20);
}

void TestField() {
    fr::Field f = fr::GameGrid();
    Check("field: the game's grid is 7 x 5", f.nx == 7 && f.ny == 5 && f.h.size() == 35);
    float x, y;
    fr::Spot(f, 34, &x, &y);
    Check("field: its far corner", std::fabs(x - 132.0f) < 1e-3f && std::fabs(y - 60.0f) < 1e-3f);
    for (int k = 0; k < 35; ++k) {
        fr::Spot(f, k, &x, &y);
        f.h[k] = 0.1f * x;
        f.has[k] = 1;
    }
    f.has[10] = 0;              // a missing ray
    f.h[17] = 70.0f;            // a branch over the middle row
    f.h[0] = 500.0f;            // far over the middle: not ground
    int answered = 0;
    const char* why = "";
    Check("field: made whole", fr::Complete(&f, 0.0f, &answered, &why) && answered == 32);
    fr::Spot(f, 10, &x, &y);
    Check("field: a missing ray from its neighbours", std::fabs(f.h[10] - 0.1f * x) < 1.0f);
    fr::Spot(f, 17, &x, &y);
    Check("field: a spike dropped", std::fabs(f.h[17] - 0.1f * x) < 1.0f);
    Check("field: a ray far off dropped", std::fabs(f.h[0] - (-13.2f)) < 5.0f);
    Check("field: between the rays, bilinear", std::fabs(f.At(22.0f, -100.0f) - 2.2f) < 0.05f);
    Check("field: outside, its edge", std::fabs(f.At(-500.0f, -100.0f) - f.At(-132.0f, -100.0f)) < 1e-4f);
    fr::Field few = fr::GameGrid();
    for (int k = 0; k < 20; ++k) few.has[k] = 1;
    Check("field: too few rays refused", !fr::Complete(&few, 0.0f, &answered, &why));
    // A skeleton that is not Jin's is refused.
    std::vector<hb::Joint> small(100);
    fr::Result r;
    const std::vector<hb::M4> rest = hb::RestPose(small);
    Check("skeleton: not Jin's refused", !fr::Settle(small, rest, rest, f, 1, &r) && !r.ok);
}

}  // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    TestField();
    TestFlat();
    TestSlopeAndStep();
    TestSeeds();
    std::printf("fallen_ragdoll_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
