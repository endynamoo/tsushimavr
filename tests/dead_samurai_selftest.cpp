// Offline checks for the dead samurai and the weapons beside it at the spirit start
// (src/game/DeadSamurai.h, docs/SPIRIT-CREATOR.md stage B): spirit_creator.txt's `body`, `weapons` and
// `distance`, the headings tried, the ground's checks, the layout (the body across the way the samurai
// looks, the blades' frames rigid and between the samurai and the body), the body's vertices from a
// model (recentred, its lowest point at 0, its length along X, a colour per part).
//   build\bin\dead_samurai_selftest.exe [--install <game dir>]
// --install reads each pose's mesh from that install (read only) at the body's budget, as the game does.

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "game/DeadSamurai.h"
#include "game/ItemModelIndex.h"
#include "game/ItemModelLoad.h"
#include "game/NativeSword.h"
#include "game/SpiritCreator.h"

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

namespace ds = tsv::deadsamurai;
namespace sc = tsv::spiritcreator;

bool Near(float a, float b, float e = 0.01f) { return std::fabs(a - b) <= e; }

void TestWords() {
    sc::Config c = sc::Parse("on\n", true);
    Check("words: left out unless the file says so", c.on && !c.body && !c.weapons && c.distanceCm == 260 && c.bad == 0);
    c = sc::Parse("on\ntest\nbody on\nweapons on\n", true);
    Check("words: the headset test's file (Jin's own model)", c.on && c.test && c.body && c.weapons && c.pose == 0 &&
                                                                 sc::kPoses[0].mesh == nullptr && c.bad == 0);
    c = sc::Parse("body up2 weapons off distance 400", true);
    Check("words: a pose by name turns the body on", c.body && c.pose == 4 && !c.weapons && c.distanceCm == 400 && c.bad == 0);
    c = sc::Parse("body sideways\nweapons maybe\ndistance 90\ndistance 700\n", true);
    Check("words: unknown or out of range keep the defaults",
          !c.body && c.pose == 0 && !c.weapons && c.distanceCm == 260 && c.bad == 4);
    c = sc::Parse("body on\nbody off\n", true);
    Check("words: the last one wins", !c.body);
    sc::Config a = sc::Parse("body on", true), b = sc::Parse("body down2", true);
    Check("words: a pose is a change", !sc::SameConfig(a, b));
    Check("words: described", sc::Describe(b).find("corpse_samurai_b_face_down_a_geom") != std::string::npos &&
                                   sc::Describe(sc::Parse("", true)).find("NOT shown") != std::string::npos);
    // Every pose's mesh is in the mod's index (read from the install at runtime).
    int indexed = 0;
    for (const sc::PoseName& p : sc::kPoses) {
        if (!p.mesh) {  // Jin's own model (HeroBody.h: hero_body_selftest)
            ++indexed;
            continue;
        }
        for (int i = 0; i < tsv::itemmodel::index::kMeshCount; ++i) {
            if (std::string(tsv::itemmodel::index::kMeshes[i].name) == p.mesh) {
                ++indexed;
                break;
            }
        }
    }
    Check("words: every pose's mesh is indexed", indexed == sc::kPoseCount);
}

void TestHeadings() {
    float h[ds::kCandidates];
    ds::Headings(1.0f, h);
    Check("headings: the gaze first", Near(h[0], 1.0f));
    Check("headings: then either side, 45 degrees at a time",
          Near(h[1], 1.0f + ds::kPi / 4) && Near(h[2], 1.0f - ds::kPi / 4) && Near(h[7], 1.0f + ds::kPi));
    const ds::Frame f = ds::FrameOf(0.0f);
    Check("headings: forward +x, across to the right (-y)", Near(f.forward[0], 1.0f) && Near(f.across[1], -1.0f));
    const float feet[3] = {100.0f, 200.0f, -450.0f};
    float spots[3][2];
    ds::RaySpots(feet, 0.0f, 260.0f, 95.0f, spots);
    Check("headings: the middle ray ahead, its ends across",
          Near(spots[0][0], 360.0f) && Near(spots[0][1], 200.0f) && Near(spots[1][1], 105.0f) &&
              Near(spots[2][1], 295.0f) && Near(spots[1][0], 360.0f));
}

void TestGround() {
    const char* why = "";
    float z = 0.0f;
    ds::Ground g[3] = {{true, -448.0f, 14}, {true, -440.0f, 14}, {true, -455.0f, 9}};
    Check("ground: sand near the feet, flat enough", ds::Usable(g, -450.0f, &z, &why) && Near(z, -448.0f));
    g[1].surface = ds::kWater;
    Check("ground: water refused", !ds::Usable(g, -450.0f, &z, &why) && std::string(why) == "water");
    g[1] = {true, -440.0f, ds::kPuddle};
    Check("ground: a puddle refused", !ds::Usable(g, -450.0f, &z, &why));
    g[1] = {false, 0.0f, -1};
    Check("ground: a miss refused", !ds::Usable(g, -450.0f, &z, &why));
    g[1] = {true, -350.0f, 9};
    Check("ground: too far above the feet refused", !ds::Usable(g, -450.0f, &z, &why));
    g[1] = {true, -420.0f, 9};
    Check("ground: 35 cm apart is not flat enough",
          !ds::Usable(g, -450.0f, &z, &why));
    g[1] = {true, -428.0f, 9};
    Check("ground: 27 cm apart is flat enough", ds::Usable(g, -450.0f, &z, &why));
}

void TestLayout() {
    const float feet[3] = {60334.0f, -266742.0f, -453.0f};
    const float heading = 0.7f;
    const ds::Layout l = ds::Lay(feet, heading, 260.0f, -449.0f);
    Check("layout: known", l.known);
    const float dx = l.origin[0] - feet[0], dy = l.origin[1] - feet[1];
    Check("layout: the body 2.6 m the way he looks", Near(std::hypot(dx, dy), 260.0f, 0.1f) &&
                                                        Near(std::atan2(dy, dx), heading, 0.001f));
    Check("layout: it sits a little into the ground", Near(l.origin[2], -449.0f - ds::kSinkCm));
    const float cz = l.x[0] * l.y[1] - l.x[1] * l.y[0];
    Check("layout: its axes a rotation (x across, y away, z up)",
          Near(cz, 1.0f) && Near(l.z[2], 1.0f) && Near(l.x[0] * l.y[0] + l.x[1] * l.y[1], 0.0f));
    Check("layout: the blades' frames are rigid", tsv::nativesword::Rigid(l.katana) && tsv::nativesword::Rigid(l.tanto));
    // Right-handed: x . (y cross z) == 1.
    const auto det = [](const float* m) {
        return m[0] * (m[5] * m[10] - m[6] * m[9]) - m[1] * (m[4] * m[10] - m[6] * m[8]) +
               m[2] * (m[4] * m[9] - m[5] * m[8]);
    };
    Check("layout: the blades' frames are right-handed", Near(det(l.katana), 1.0f) && Near(det(l.tanto), 1.0f));
    Check("layout: the blades start just above the ground",
          Near(l.katana[14], -449.0f + ds::kWeaponDropCm) && Near(l.tanto[14], -449.0f + ds::kWeaponDropCm));
    const auto ahead = [&](const float* m) {
        return (m[12] - feet[0]) * std::cos(heading) + (m[13] - feet[1]) * std::sin(heading);
    };
    Check("layout: the blades between the samurai and the body",
          ahead(l.katana) > 100.0f && ahead(l.katana) < 260.0f && ahead(l.tanto) > 100.0f && ahead(l.tanto) < 260.0f);
    const float apart = std::hypot(l.katana[12] - l.tanto[12], l.katana[13] - l.tanto[13]);
    Check("layout: the blades apart (not one on the other)", apart > 50.0f);
    // A fallen body (FallenRagdoll.h): a compact one leaves the blades where they were; one reaching toward the
    // samurai moves them clear of it, each over its own ground.
    ds::Layout m = l;
    ds::LayBlades(&m, -40.0f, -449.0f, -449.0f);
    Check("layout: blades beside a compact fallen body stay", Near(m.katana[12], l.katana[12]) && Near(m.katana[13], l.katana[13]) &&
                                                               Near(m.tanto[12], l.tanto[12]) && Near(m.tanto[13], l.tanto[13]));
    ds::LayBlades(&m, -90.0f, -440.0f, -445.0f);
    Check("layout: blades clear of a body reaching toward the samurai",
          ahead(m.katana) < ahead(l.katana) - 30.0f && ahead(m.tanto) < ahead(l.tanto) - 30.0f &&
              Near(m.katana[14], -440.0f + ds::kWeaponDropCm) && Near(m.tanto[14], -445.0f + ds::kWeaponDropCm) &&
              tsv::nativesword::Rigid(m.katana) && tsv::nativesword::Rigid(m.tanto));
    Check("layout: the katana lies along the body", Near(l.katana[8], l.x[0]) && Near(l.katana[9], l.x[1]));
    const tsv::gadgetmesh::Placed p = ds::BodyPlaced(l);
    Check("layout: the painter's shape", p.shape == tsv::gadgetmesh::kDeadBody && Near(p.origin[0], l.origin[0]));
    const float nearEye[3] = {feet[0], feet[1], feet[2] + 160.0f};
    const float farEye[3] = {feet[0] + 20000.0f, feet[1], feet[2]};
    // The wake after Rise: five tongues along the body, rising and fading, none after kWakeSeconds.
    {
        tsv::flame::Tongue t[ds::kWakeTongues];
        const int a = ds::WakeTongues(l, 95.0f, 0.5f, t);
        const float early = t[0].bright, low = t[0].height;
        const int b = ds::WakeTongues(l, 95.0f, 3.0f, t);
        const float mid = t[0].bright, high = t[0].height;
        const float spread = std::hypot(t[0].at[0] - t[4].at[0], t[0].at[1] - t[4].at[1]);
        Check("wake: tongues along the body, rising and brightening",
              a == ds::kWakeTongues && b == ds::kWakeTongues && early < mid && low < high && spread > 100.0f &&
                  Near(t[2].at[2], l.origin[2] + 15.0f));
        Check("wake: none after it, none before it, none without a place",
              ds::WakeTongues(l, 95.0f, ds::kWakeSeconds + 0.1f, t) == 0 && ds::WakeTongues(l, 95.0f, -0.1f, t) == 0 &&
                  ds::WakeTongues(ds::Layout{}, 95.0f, 1.0f, t) == 0);
    }
    Check("layout: drawn near, not far", ds::InSight(l, nearEye) && !ds::InSight(l, farEye) &&
                                             !ds::InSight(ds::Layout{}, nearEye));
    // Bout 407: drawn in every image from 56 m away. Now within 60 m and only when in the view.
    {
        const float at56[3] = {l.origin[0] + 5600.0f, l.origin[1], l.origin[2] + 160.0f};
        const float at70[3] = {l.origin[0] + 7000.0f, l.origin[1], l.origin[2] + 160.0f};
        Check("layout: drawn at 56 m, not at 70 m", ds::InSight(l, at56) && !ds::InSight(l, at70));
        // A camera 5 m off along +x, looking back at it (forward -x), then away from it (forward +x).
        const float o[3] = {l.origin[0] + 500.0f, l.origin[1], l.origin[2] + 160.0f};
        const float toward[16] = {-1, 0, 0, 0, 0, -1, 0, 0, 0, 0, 1, 0, o[0], o[1], o[2], 1};
        const float away[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, o[0], o[1], o[2], 1};
        const float distant[16] = {-1, 0, 0, 0, 0, -1, 0, 0, 0, 0, 1, 0, l.origin[0] + 7000.0f, l.origin[1], o[2], 1};
        // Looking up and to the side: its ball (130 cm) out of a 45-degree view.
        const float aside[16] = {0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1, 0, o[0], o[1], o[2], 1};
        Check("sight: in view, drawn", ds::BodySight(l, 130.0f, toward, 1.0f, 1.0f) == ds::Sight::kDrawn);
        Check("sight: behind the eye, left out", ds::BodySight(l, 130.0f, away, 1.0f, 1.0f) == ds::Sight::kOutOfView);
        Check("sight: off to the side, left out", ds::BodySight(l, 130.0f, aside, 1.0f, 1.0f) == ds::Sight::kOutOfView);
        Check("sight: beyond 60 m, left out as far", ds::BodySight(l, 130.0f, distant, 1.0f, 1.0f) == ds::Sight::kFar);
        Check("sight: its ball reaching into the view's edge, drawn",
              ds::BodySight(l, 600.0f, aside, 1.0f, 1.0f) == ds::Sight::kDrawn);
        Check("sight: not laid, never", ds::BodySight(ds::Layout{}, 130.0f, toward, 1.0f, 1.0f) == ds::Sight::kFar);
    }
    // Its own depth bias: a few cm, not game_depth.txt's 12 (grass and stones in front of it hide it).
    {
        tsv::gadgetmesh::Instance in;
        const float camera[16] = {-1, 0, 0, 0, 0, -1, 0, 0, 0, 0, 1, 0, l.origin[0] + 1000.0f, l.origin[1],
                                  l.origin[2] + 160.0f, 1};
        Check("bias: projected", tsv::gadgetmesh::Project(p, camera, 1.0f, 1.0f, 1.0f, &in));
        const float metres = std::sqrt(1000.0f * 1000.0f + 160.0f * 160.0f) / 100.0f;
        Check("bias: 2 cm and 0.4 cm a metre off", Near(in.depthBias, ds::kBodyBiasCm + ds::kBodyBiasPerMetreCm * metres, 0.01f) &&
                                                       in.depthBias < 7.0f);
        tsv::gadgetmesh::Placed gadget;
        gadget.shape = tsv::gadgetmesh::kGourd;
        gadget.origin[0] = l.origin[0];
        gadget.origin[1] = l.origin[1];
        gadget.origin[2] = l.origin[2];
        Check("bias: a gadget keeps game_depth.txt's",
              tsv::gadgetmesh::Project(gadget, camera, 1.0f, 1.0f, 1.0f, &in) && in.depthBias < 0.0f);
    }
}

// The body at a respawn (the owner, bout 407): the spirit start's alone; `test` lays it again each time.
void TestRespawn() {
    Check("respawn: shipped, a laid body is cleared",
          ds::OnRespawn(false, true, true) == ds::AtRespawn::kClear);
    Check("respawn: shipped, none laid, nothing", ds::OnRespawn(false, true, false) == ds::AtRespawn::kNothing);
    Check("respawn: test, laid again (laid or not)", ds::OnRespawn(true, true, true) == ds::AtRespawn::kLayAgain &&
                                                         ds::OnRespawn(true, true, false) == ds::AtRespawn::kLayAgain);
    Check("respawn: body off, nothing", ds::OnRespawn(true, false, true) == ds::AtRespawn::kNothing &&
                                            ds::OnRespawn(false, false, true) == ds::AtRespawn::kNothing);
    Check("respawn: named", std::string(ds::AtRespawnName(ds::AtRespawn::kClear)).find("spirit start") != std::string::npos);
    // The moment says whether it is `test`'s (the log says which path laid the body).
    sc::Config c = sc::Parse("on\ntest\nbody on\n", true);
    sc::Moment m;
    sc::Seen s;
    s.now = 1000;
    s.play = true;
    m.Update(c, s);
    Check("respawn: the test moment knows it is the test's", m.Active() && m.test());
    sc::Moment n;
    sc::Config plain = sc::Parse("on\nbody on\n", true);
    sc::Seen t;
    t.now = 1000;
    n.Update(plain, t);
    t.now = 1500;
    t.spiritDone = true;
    n.Update(plain, t);
    Check("respawn: the spirit start's moment is not the test's", n.Active() && !n.test());
}

// A box-like model: 2 parts, longer along Y (so it is turned), lowest at z 10.
tsv::itemmodel::Model Box(std::vector<uint32_t>* ends) {
    tsv::itemmodel::Model m;
    const float pts[4][3] = {{-20.0f, -90.0f, 10.0f}, {20.0f, -90.0f, 10.0f}, {20.0f, 110.0f, 30.0f}, {-20.0f, 110.0f, 50.0f}};
    for (const auto& p : pts) {
        for (int k = 0; k < 3; ++k) {
            m.p.push_back(p[k]);
            m.lo[k] = std::fmin(m.lo[k], p[k]);
            m.hi[k] = std::fmax(m.hi[k], p[k]);
        }
        m.n.push_back(1.0f);
        m.n.push_back(0.0f);
        m.n.push_back(0.0f);
    }
    m.index = {0, 1, 2, 0, 2, 3};
    ends->push_back(3);
    ends->push_back(6);
    return m;
}

void TestBody() {
    std::vector<uint32_t> ends;
    const tsv::itemmodel::Model m = Box(&ends);
    std::vector<tsv::gadgetmesh::Vertex> v;
    ds::BodyInfo info;
    Check("body: built", ds::BuildBody(m, ends, &v, &info) && v.size() == 6 && info.triangles == 2);
    Check("body: its length along X (turned a quarter)", info.turned && Near(info.length, 200.0f) && Near(info.width, 40.0f));
    float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
    for (const auto& x : v) {
        for (int k = 0; k < 3; ++k) {
            lo[k] = std::fmin(lo[k], x.p[k]);
            hi[k] = std::fmax(hi[k], x.p[k]);
        }
    }
    Check("body: centred, its lowest point at 0", Near(lo[0], -100.0f) && Near(hi[0], 100.0f) && Near(lo[1], -20.0f) &&
                                                     Near(hi[1], 20.0f) && Near(lo[2], 0.0f) && Near(hi[2], 40.0f));
    Check("body: the normals turned with it ((1,0,0) -> (0,-1,0))", Near(v[0].n[0], 0.0f) && Near(v[0].n[1], -1.0f));
    float c0[3], c1[3];
    ds::PartColour(0, c0);
    ds::PartColour(1, c1);
    Check("body: a colour per part", Near(v[0].c[0], c0[0]) && Near(v[2].c[2], c0[2]) && Near(v[3].c[2], c1[2]) &&
                                         Near(v[5].c[0], c1[0]) && !Near(c0[2], c1[2]));
    Check("body: no metal", v[0].m == 0.0f);
    std::vector<uint32_t> none;
    Check("body: no part ends is one part", ds::BuildBody(m, none, &v, &info) && Near(v[5].c[0], c0[0]));
    Check("body: an empty model is refused", !ds::BuildBody(tsv::itemmodel::Model{}, ends, &v, &info) && v.empty());
    // A head: a small compact part (under 15% of the triangles, no side over 45 cm) is skin.
    {
        tsv::itemmodel::Model h;
        const auto add = [&h](float x, float y, float z) {
            h.p.push_back(x);
            h.p.push_back(y);
            h.p.push_back(z);
            h.n.push_back(0.0f);
            h.n.push_back(0.0f);
            h.n.push_back(1.0f);
            h.lo[0] = std::fmin(h.lo[0], x), h.lo[1] = std::fmin(h.lo[1], y), h.lo[2] = std::fmin(h.lo[2], z);
            h.hi[0] = std::fmax(h.hi[0], x), h.hi[1] = std::fmax(h.hi[1], y), h.hi[2] = std::fmax(h.hi[2], z);
        };
        for (int t = 0; t < 9; ++t) {  // the body: 9 triangles over 2 m
            add(-100.0f + 20.0f * t, -30.0f, 0.0f);
            add(-80.0f + 20.0f * t, 30.0f, 0.0f);
            add(-90.0f + 20.0f * t, 0.0f, 30.0f);
        }
        add(80.0f, -10.0f, 5.0f);  // the head: one triangle of 20 cm
        add(100.0f, 10.0f, 5.0f);
        add(90.0f, 0.0f, 25.0f);
        for (uint32_t i = 0; i < 30; ++i) h.index.push_back(i);
        const std::vector<uint32_t> parts = {27, 30};
        Check("body: the head's part is skin, the body's armour",
              ds::BuildBody(h, parts, &v, &info) && v.size() == 30 && Near(v[29].c[0], ds::kSkin[0]) &&
                  Near(v[0].c[0], c0[0]));
    }
    Check("body: a runtime shape of the painter", tsv::gadgetmesh::IsRuntimeShape(tsv::gadgetmesh::kDeadBody) &&
                                                     !tsv::gadgetmesh::IsRuntimeShape(tsv::gadgetmesh::kGourd));
}

// --install: each pose's mesh from a real install at the body's budget.
void Install(const std::string& dir) {
    namespace im = tsv::itemmodel;
    im::Archives archives([dir](const std::string& name) -> tsv::classbank::FileRead {
        const std::string path = dir + "/cache_pc/psarc/" + name;
        FILE* f = std::fopen(path.c_str(), "rb");
        if (!f) return tsv::classbank::FileRead();
        return [f](uint64_t offset, void* dst, size_t n) {
            if (_fseeki64(f, static_cast<long long>(offset), SEEK_SET) != 0) return false;
            return std::fread(dst, 1, n, f) == n;
        };
    });
    int ok = 0;
    for (const sc::PoseName& p : sc::kPoses) {
        const im::index::Mesh* mesh = nullptr;
        for (int i = 0; i < im::index::kMeshCount; ++i) {
            if (p.mesh && std::string(im::index::kMeshes[i].name) == p.mesh) mesh = &im::index::kMeshes[i];
        }
        im::Model model;
        im::Loaded info;
        std::vector<uint32_t> ends;
        std::vector<tsv::gadgetmesh::Vertex> v;
        ds::BodyInfo body;
        const char* why = "not indexed";
        const bool read = mesh && im::LoadIndexed(*mesh, &archives, &model, &info, &why, ds::kMostTriangles, &ends) &&
                          ds::BuildBody(model, ends, &v, &body);
        if (!p.mesh) continue;  // Jin's own model: hero_body_selftest --install
        if (!read) {
            std::printf("  %-6s %-36s NOT read: %s\n", p.word, p.mesh, why);
            continue;
        }
        ++ok;
        std::printf("  %-6s %-36s class %2d, %d part(s), %6d tris, %.1f MB, box %.0f x %.0f x %.0f cm%s\n", p.word,
                    p.mesh, info.cls, info.parts, body.triangles, v.size() * sizeof(v[0]) / 1048576.0, body.length,
                    body.width, body.height, body.turned ? " (turned)" : "");
        // Each part: its triangles and box (which part is armour, cloth or skin: PartColour's guess).
        uint32_t from = 0;
        for (size_t k = 0; k < ends.size(); ++k) {
            float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
            for (uint32_t i = from; i < ends[k] && i < v.size(); ++i) {
                for (int c = 0; c < 3; ++c) {
                    lo[c] = std::fmin(lo[c], v[i].p[c]);
                    hi[c] = std::fmax(hi[c], v[i].p[c]);
                }
            }
            std::printf("      part %zu: %5u tris, x %4.0f..%4.0f y %4.0f..%4.0f z %3.0f..%3.0f\n", k, (ends[k] - from) / 3,
                        lo[0], hi[0], lo[1], hi[1], lo[2], hi[2]);
            from = ends[k];
        }
    }
    std::printf("install: %d of %d poses read\n", ok, sc::kPoseCount);
    Check("install: every lying body's pose read", ok == sc::kPoseCount - 1);
}

}  // namespace

int main(int argc, char** argv) {
    TestWords();
    TestHeadings();
    TestGround();
    TestLayout();
    TestRespawn();
    TestBody();
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::string(argv[i]) == "--install") Install(argv[i + 1]);
    }
    std::printf("dead_samurai_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
