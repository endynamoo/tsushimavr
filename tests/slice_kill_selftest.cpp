// Offline checks for a killed man sliced again and again (src/game/SliceKill.h, docs/MESH-SLICING.md stage R2,
// 2026-12-22): the words, his joints under the 17 roles, the pieces' poses to the bone worker, his meshes cut by the
// physics' records, the ground's field and the blades' images. A made-up body (slice_test_body.h) in the game's own
// vertex layout, with a real ragdoll (Ragdoll.h) and real pieces (BodyPieces.h) under it.
//   build\bin\slice_kill_selftest.exe

#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <mutex>
#include <memory>
#include <set>
#include <thread>

#include "game/SliceKill.h"
#include "render/SliceHalve.h"
#include "slice_test_body.h"

using namespace tsv;
using namespace tsv::slicekill;
using ragdoll::V3;

namespace {

int g_checks = 0, g_failures = 0;
bool Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    }
    return ok;
}
double Now() {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// The test body's 12 joints, and those the ragdoll wants besides: abdomen, feet and shins; 17 is a finger, 18 a robe's
// joint no role owns.
constexpr int kAll = 19;
constexpr float kPlace[kAll][3] = {{0, 0, 85},    {0, 0, 115},  {0, 0, 150},   {0, 0, 160},  {0, 22, 142}, {0, 50, 140}, {0, 74, 138},
                                   {0, -22, 142}, {0, -50, 140}, {0, -74, 138}, {0, 9, 79},  {0, -9, 79},  {0, 0, 97},   {0, 10, 42},
                                   {0, 11, 8},    {0, -10, 42}, {0, -11, 8},   {0, 78, 138}, {8, 12, 50}};
constexpr int16_t kRoleJoint[kRoles] = {0, 12, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 13, 14, 11, 15, 16};

struct Man {
    std::vector<float> binds;  // inverse, cm
    int8_t owner[kAll];
    Pose bind;                 // m
    Man() {
        for (auto& o : owner) o = -1;
        for (int k = 0; k < kRoles; ++k) owner[kRoleJoint[k]] = static_cast<int8_t>(k);
        owner[17] = ragdoll::kHandL;
        binds.assign(kAll * 12, 0.0f);
        for (int j = 0; j < kAll; ++j) {
            const Bone b = BindOf(j);
            float m[12];
            RowsOf(b, m);
            Check("bind: has an inverse", InverseRow(m, &binds[static_cast<size_t>(j) * 12]));
        }
        for (int k = 0; k < kRoles; ++k) {
            bind.bone[k] = BindOf(kRoleJoint[k]);
            bind.valid |= 1u << k;
        }
    }
    static Bone BindOf(int j) {
        Bone b;
        b.p = V3(kPlace[j][0], kPlace[j][1], kPlace[j][2]) * 0.01f;
        b.q = ragdoll::AxisAngle(V3(0.3f + 0.1f * static_cast<float>(j), -0.7f, 0.2f), 0.3f + 0.4f * static_cast<float>(j));
        return b;
    }
    static void RowsOf(const Bone& b, float m[12]) {  // cm
        for (int c = 0; c < 3; ++c) {
            const Vec3 v = ragdoll::Rotate(b.q, V3(c == 0, c == 1, c == 2));
            m[c] = v.x;
            m[4 + c] = v.y;
            m[8 + c] = v.z;
        }
        m[3] = b.p.x * 100.0f;
        m[7] = b.p.y * 100.0f;
        m[11] = b.p.z * 100.0f;
    }
    // The game's palette for a pose: every joint's world x its inverse bind. A joint with no role is with the pelvis.
    std::vector<float> Rows(const Pose& pose) const {
        std::vector<float> rows(kAll * 12);
        for (int j = 0; j < kAll; ++j) {
            const int k = owner[j] < 0 ? ragdoll::kPelvis : owner[j];
            const Bone was = bind.bone[k], own = BindOf(j);
            Bone w;
            w.p = pose.bone[k].p + ragdoll::Rotate(pose.bone[k].q, ragdoll::Unrotate(was.q, own.p - was.p));
            w.q = pose.bone[k].q * (ragdoll::Conj(was.q) * own.q);
            float a[12];
            RowsOf(w, a);
            const float* b = &binds[static_cast<size_t>(j) * 12];
            float* o = &rows[static_cast<size_t>(j) * 12];
            for (int i = 0; i < 3; ++i) {
                for (int c = 0; c < 4; ++c) {
                    o[i * 4 + c] = a[i * 4] * b[c] + a[i * 4 + 1] * b[4 + c] + a[i * 4 + 2] * b[8 + c] + (c == 3 ? a[i * 4 + 3] : 0.0f);
                }
            }
        }
        return rows;
    }
};
const Man& TheMan() {
    static const Man m;
    return m;
}
Pose Shifted(Pose p, Vec3 by) {
    for (Bone& b : p.bone) b.p = b.p + by;
    return p;
}
std::unique_ptr<ragdoll::Ragdoll> Corpse(float seconds, Vec3 thrown) {
    ragdoll::Config c;
    c.gravity = V3(0, 0, -13.0f);
    auto r = std::make_unique<ragdoll::Ragdoll>();
    r->Init(TheMan().bind, nullptr, 0.0f, c, ragdoll::Ground{});
    for (int i = 0; i < ragdoll::kBodies; ++i) r->body(i).v = thrown;
    for (float t = 0.0f; t < seconds; t += 1.0f / 90.0f) r->Step(1.0f / 90.0f);
    return r;
}
float Off(const std::vector<float>& a, const float* b, int joints) {
    float worst = 0.0f;
    for (int i = 0; i < joints * 12; ++i) worst = std::fmax(worst, std::fabs(a[static_cast<size_t>(i)] - b[i]) * (i % 4 == 3 ? 0.01f : 1.0f));
    return worst;
}

void TestWords() {
    Words w = ParseWords("");
    Check("words: an empty file is off", !w.there && !w.on);
    w = ParseWords("kill\n");
    Check("words: kill", w.there && w.on && w.bodies == 4 && w.blood && !w.gravitySet && !w.unknown[0]);
    w = ParseWords("# a note\nkill off");
    Check("words: kill off", w.there && !w.on);
    w = ParseWords("kill bodies 2 thrown 0.5 blood off speed 3 gravity 9.8 hold 9000");
    Check("words: numbers", w.on && w.bodies == 2 && w.thrown == 0.5f && !w.blood && w.tuning.speed == 3.0f && w.gravitySet &&
                                w.tuning.gravity == 9.8f && w.tuning.hold == 3.0f);
    w = ParseWords("kill wobble 3");
    Check("words: what is not known is said, the rest stays", w.on && std::string(w.unknown) == "wobble");
    Check("words: the stage 0 probe and the proof are not this", !ParseWords("halves 3").there && !ParseWords("mark").there && !ParseWords("halves kill").there);
    const slice::Config c = slice::ParseConfig("kill speed 3");
    Check("words: the probe leaves a file with `kill` alone", c.mode == slice::Mode::Off && !c.halves);
}

void TestRig() {
    const Man& man = TheMan();
    const auto r = Corpse(0.35f, V3(1.0f, 0.5f, 0));
    Pose at;
    r->GetPose(&at);
    const Vec3 world = V3(812.0f, -433.0f, 27.0f);
    const std::vector<float> rows = man.Rows(Shifted(at, world));
    RoleRig rig;
    const char* why = "";
    Check("rig: made from a frame of his", rig.Make(rows.data(), man.binds.data(), kAll, man.owner, kRoleJoint, &why));
    Check("rig: one joint had no role", rig.adopted == 1 && rig.role[18] == ragdoll::kShinL);
    float worst = 0.0f;
    for (int k = 0; k < kRoles; ++k) worst = std::fmax(worst, ragdoll::Length(rig.rest.bone[k].p - at.bone[k].p - world));
    Check("rig: his roles come out of his own rows", worst < 0.001f);
    // Another pose: his rows from the roles alone.
    for (int i = 0; i < 60; ++i) r->Step(1.0f / 90.0f);
    Pose later;
    r->GetPose(&later);
    const std::vector<float> want = man.Rows(later);
    std::vector<float> got(kAll * 12);
    for (int j = 0; j < 18; ++j) rig.Row(j, later.bone[rig.role[static_cast<size_t>(j)]], 100.0f, &got[static_cast<size_t>(j) * 12]);
    worst = Off(want, got.data(), 18);
    if (!Check("rig: another pose's rows", worst < 0.002f)) std::printf("  %g\n", worst);
    int16_t joint[kRoles];
    std::memcpy(joint, kRoleJoint, sizeof(joint));
    joint[4] = -1;
    Check("rig: a role with no joint is refused", !rig.Make(rows.data(), man.binds.data(), kAll, man.owner, joint, &why) && why[0]);
    std::vector<float> flat(kAll * 12, 0.0f);
    Check("rig: no bind is refused", !rig.Make(rows.data(), flat.data(), kAll, man.owner, kRoleJoint, &why));
}

void TestFrames() {
    const Man& man = TheMan();
    const auto r = Corpse(0.2f, V3(1, 0, 0));
    auto b = std::make_unique<pieces::Sliced>();
    Check("frames: pieces begin", b->Begin(*r));
    const Vec3 world = V3(300, 200, 10);
    auto p = std::make_unique<Posing>();
    const char* why = "";
    Pose at;
    r->GetPose(&at);
    std::vector<float> his = man.Rows(Shifted(at, world));
    p->rig.Make(his.data(), man.binds.data(), kAll, man.owner, kRoleJoint, &why);
    uint16_t joints[18];
    for (uint16_t j = 0; j < 18; ++j) joints[j] = j;
    std::vector<float> out(kAll * 12);
    Check("frames: none yet: not posed", !PieceRows(p.get(), 0, joints, 18, his.data(), kAll, out.data()) && !p->shown);
    Pose drawn[6];
    for (int i = 0; i < 6; ++i) {
        r->Step(1.0f / 45.0f);
        b->Carry(*r);
        r->GetPose(&drawn[i]);
        drawn[i] = Shifted(drawn[i], world);
        Publish(*b, world, drawn[i], nullptr, 1.0f, true, &p->frames.Begin());
        p->frames.End();
    }
    for (int i = 2; i < 6; ++i) {  // the palette of an older frame gets that frame's pose
        his = man.Rows(drawn[i]);
        Check("frames: posed", PieceRows(p.get(), 0, joints, 18, his.data(), kAll, out.data()));
        const float off = Off(his, out.data(), 18);
        if (!Check("frames: a whole man is drawn just as he is, whichever frame it is", off < 0.002f)) std::printf("  %d: %g\n", i, off);
    }
    Check("frames: the bone worker says the cut is on", p->shown);
    // Cut: the piece not yet drawn apart is gathered from those it became; their own ids are posed apart.
    const uint32_t whole = b->at(0).id;
    pieces::CutOrder o;
    o.piece = whole;
    o.point = r->body(ragdoll::kBAbdomen).x;
    o.normal = V3(0, 0, 1);
    o.way = V3(0, 1, 0);
    o.speed = 8.0f;
    const pieces::CutResult cut = b->Cut(o);
    Check("frames: cut in two", cut.why == pieces::Why::Cut && cut.count == 2);
    for (int i = 0; i < cut.count; ++i) p->line.Add(cut.piece[i], whole);
    Pose now;
    r->GetPose(&now);
    now = Shifted(now, world);
    Publish(*b, world, now, nullptr, 1.0f, false, &p->frames.Begin());
    p->frames.End();
    his = man.Rows(now);
    Check("frames: the whole mesh, from its pieces", PieceRows(p.get(), 0, joints, 18, his.data(), kAll, out.data()) && Off(his, out.data(), 18) < 0.003f);
    for (int i = 0; i < 2; ++i) {
        Check("frames: a new piece starts where he is", PieceRows(p.get(), cut.piece[i], joints, 18, his.data(), kAll, out.data()) && Off(his, out.data(), 18) < 0.003f);
    }
    for (int i = 0; i < 30; ++i) b->Step(1.0f / 90.0f);
    Publish(*b, world, now, nullptr, 1.0f, false, &p->frames.Begin());
    p->frames.End();
    std::vector<float> other(kAll * 12);
    PieceRows(p.get(), cut.piece[0], joints, 18, his.data(), kAll, out.data());
    PieceRows(p.get(), cut.piece[1], joints, 18, his.data(), kAll, other.data());
    Check("frames: apart later", Off(out, other.data(), 18) > 0.02f);
    p->stuck = true;
    PieceRows(p.get(), 0, joints, 18, his.data(), kAll, other.data());
    Check("frames: a cut that could not be drawn: all of him goes with the heavier piece", Off(out, other.data(), 18) < 0.0001f);
    Check("frames: a piece nobody knows is not posed", !PieceRows(p.get(), 999, joints, 18, his.data(), kAll, other.data()));
    Check("frames: the lineage", p->line.Under(cut.piece[1], whole) && !p->line.Under(whole, cut.piece[1]));

    // Two threads: a reader never has half a frame.
    std::atomic<bool> stop{false};
    std::atomic<int> torn{0}, read{0};
    auto q = std::make_unique<Posing>();
    q->rig = p->rig;
    std::thread reader([&] {
        std::vector<float> mine(kAll * 12);
        while (!stop) {
            if (!PieceRows(q.get(), 7, joints, 18, his.data(), kAll, mine.data())) continue;
            ++read;
            // Every role at one height: rows of one frame agree.
            const float a = mine[11], c = mine[2 * 12 + 11];
            if (std::fabs((a - c) - (his[11] - his[2 * 12 + 11])) > 0.5f) ++torn;
        }
    });
    for (int i = 0; i < 40000; ++i) {
        Frame& f = q->frames.Begin();
        f.count = 1;
        f.piece[0].id = 7;
        f.piece[0].pose = Shifted(now, V3(0, 0, static_cast<float>(i % 100)));
        f.drawn = now;
        q->frames.End();
    }
    stop = true;
    reader.join();
    if (!Check("frames: never half of one", torn == 0)) std::printf("  %d of %d\n", torn.load(), read.load());
}

// --- His meshes ---

struct Loaded {
    std::vector<testbody::Source> source;
    slicedraw::Body body;
};
// Two detail classes: the same parts again.
void AddClass(Loaded* l, int c, const std::vector<testbody::Source>& parts);
std::unique_ptr<Loaded> LoadBody(int classes) {
    auto l = std::make_unique<Loaded>();
    l->source = testbody::Make();
    for (int c = 0; c < classes; ++c) AddClass(l.get(), c, l->source);
    int lost = 0;
    slicedraw::Rebind(&l->body.parts, &lost);
    l->body.living = {0};
    l->body.joints = kAll;
    return l;
}
void AddClass(Loaded* l, int c, const std::vector<testbody::Source>& parts) {
    {
        for (const auto& s : parts) {
            slicedraw::RawMesh r;
            const char* why = nullptr;
            testbody::Load(s, &r, &why);
            slicedraw::Decoded d;
            slicedraw::Decode(r, kAll, &d);
            l->body.part.push_back(static_cast<int>(l->body.part.size()));
            l->body.cls.push_back(c);
            l->body.cuts.push_back(slicedraw::Whole(r, 0));
            l->body.raw.push_back(std::move(r));
            l->body.parts.push_back(std::move(d));
        }
    }
}
void Corner(const slicedraw::Body& b, size_t part, uint32_t v, const float* rows, float q[3]) {
    const slicedraw::Decoded& d = b.parts[part];
    if (v < d.Vertices()) {
        slicedraw::Posed(rows, &d.joint[size_t{4} * v], &d.weight[size_t{4} * v], &d.position[size_t{3} * v], q);
    } else {
        const slicedraw::NewVertex& n = b.cuts[part].added[v - d.Vertices()];
        slicedraw::Posed(rows, n.joint, n.weight, n.position, q);
    }
}
// cm3 and cm2 of one class's piece (~0u: all), posed.
struct Size {
    double volume = 0.0, area = 0.0;
    size_t triangles = 0;
    float lowest = 1e30f, highest = -1e30f;
};
Size SizeOf(const slicedraw::Body& b, int cls, uint32_t id, const float* rows, float cz = 0.0f) {
    Size s;
    for (size_t i = 0; i < b.parts.size(); ++i) {
        if (b.cls[i] != cls) continue;
        for (const auto& p : b.cuts[i].pieces) {
            if (id != ~0u && p.id != id) continue;
            for (size_t t = 0; t + 2 < p.index.size(); t += 3) {
                float q[3][3];
                for (size_t k = 0; k < 3; ++k) {
                    Corner(b, i, p.index[t + k], rows, q[k]);
                    q[k][2] -= cz;
                    s.lowest = std::fmin(s.lowest, q[k][2]);
                    s.highest = std::fmax(s.highest, q[k][2]);
                }
                ++s.triangles;
                s.volume += (static_cast<double>(q[0][0]) * (q[1][1] * q[2][2] - q[1][2] * q[2][1]) -
                             static_cast<double>(q[0][1]) * (q[1][0] * q[2][2] - q[1][2] * q[2][0]) +
                             static_cast<double>(q[0][2]) * (q[1][0] * q[2][1] - q[1][1] * q[2][0])) / 6.0;
                s.area += 0.5 * ragdoll::Length(ragdoll::Cross(V3(q[1][0] - q[0][0], q[1][1] - q[0][1], q[1][2] - q[0][2]),
                                                               V3(q[2][0] - q[0][0], q[2][1] - q[0][1], q[2][2] - q[0][2])));
            }
        }
    }
    return s;
}
struct Cutting {
    std::unique_ptr<Loaded> l;
    std::unique_ptr<ragdoll::Ragdoll> r;
    std::unique_ptr<pieces::Sliced> s;
    RoleRig rig;
    Cutter cutter;
    explicit Cutting(int classes, float seconds = 0.15f) {
        l = LoadBody(classes);
        r = Corpse(seconds, V3(0.5f, 0.2f, 0));
        s = std::make_unique<pieces::Sliced>();
        s->Begin(*r);
        Pose at;
        r->GetPose(&at);
        const auto rows = TheMan().Rows(at);
        const char* why = "";
        Check("cutting: his rig", rig.Make(rows.data(), TheMan().binds.data(), kAll, TheMan().owner, kRoleJoint, &why));
        const bool ok = cutter.Build(&l->body, kAll, s->at(0).id, &why);
        if (!Check("cutting: his meshes are built", ok)) std::printf("  %s\n", why);
    }
    // The plane through every piece of the physics; the orders that came of it.
    std::vector<Order> Stroke(Vec3 at, Vec3 n) {
        std::vector<uint32_t> ids;
        for (int i = 0; i < pieces::kMostPieces; ++i) {
            if (s->at(i).used) ids.push_back(s->at(i).id);
        }
        const int had = s->Records();
        for (const uint32_t id : ids) {
            pieces::CutOrder o;
            o.piece = id;
            o.point = at;
            o.normal = n;
            o.way = ragdoll::Perpendicular(n);
            o.speed = 8.0f;
            s->Cut(o);
        }
        std::vector<Order> out;
        for (int i = had; i < s->Records(); ++i) out.push_back(OrderOf(s->record(i)));
        return out;
    }
    std::set<uint32_t> Ids() const {
        std::set<uint32_t> ids;
        for (int i = 0; i < pieces::kMostPieces; ++i) {
            if (s->at(i).used) ids.insert(s->at(i).id);
        }
        return ids;
    }
};
bool Packs(const slicedraw::Body& b, slicedraw::RowTable* rows) {
    rows->Keep(b.living);
    for (const uint32_t id : b.living) {
        if (!rows->Find(id) && !rows->Add(id, slicedraw::JointsOf(id, b.parts, b.cuts))) return false;
    }
    int clamped = 0;
    for (size_t i = 0; i < b.parts.size(); ++i) {
        slicedraw::Packed p;
        const char* why = "";
        if (!slicedraw::Pack(b.raw[i], b.parts[i], b.cuts[i], *rows, &p, &why)) {
            std::printf("  %s\n", why);
            return false;
        }
        clamped += p.clamped;
    }
    return clamped == 0;
}

void TestCutter() {
    Cutting c(2);
    Check("cutter: two classes", c.cutter.classes() == 2 && !c.cutter.full());
    Pose at;
    c.r->GetPose(&at);
    std::vector<float> rows = TheMan().Rows(at);
    const Size whole = SizeOf(c.l->body, 0, ~0u, rows.data());
    slicedraw::RowTable table(4096);
    Report rep;

    // The waist.
    const std::vector<Order> first = c.Stroke(at.bone[ragdoll::kAbdomen].p + V3(0, 0, 0.05f), V3(0, 0.1f, 0.995f));
    if (!Check("waist: the physics cut him once", first.size() == 1)) return;
    const double t = Now();
    Check("waist: applied", c.cutter.Apply(c.l->body, first[0], c.rig, &rep));
    c.cutter.Emit(&c.l->body);
    char line[400];
    rep.Print(first[0].cut, line, sizeof(line));
    std::printf("  %s (%.1f ms, both classes)\n", line, Now() - t);
    Check("waist: both classes divided, closed, nothing left open", rep.classes == 2 && rep.divided == 2 && rep.Closed() >= 1 && rep.Open() == 0 && rep.capArea > 0.05f);
    const std::set<uint32_t> ids = c.Ids();
    Check("waist: the mesh's pieces are the physics'", std::set<uint32_t>(c.l->body.living.begin(), c.l->body.living.end()) == ids && ids.size() == 2);
    // His arms hang beside the cut or not: with the chest's piece, whole.
    const uint32_t up = first[0].pieceOf[1][ragdoll::kChest], down = first[0].pieceOf[0][ragdoll::kPelvis];
    Check("waist: two names", up != down && ids.count(up) && ids.count(down));
    double sum = 0.0;
    for (int cls = 0; cls < 2; ++cls) {
        for (const uint32_t id : ids) {
            const Size s = SizeOf(c.l->body, cls, id, rows.data(), at.bone[ragdoll::kAbdomen].p.z * 100.0f);
            Check("waist: each piece in each class, its faces outward", s.triangles > 50 && s.volume > 1000.0);
            if (cls == 0) sum += s.volume;
        }
    }
    if (!Check("waist: the two are as much as he was", std::fabs(sum - whole.volume) < whole.volume * 0.02)) std::printf("  %g of %g\n", sum, whole.volume);
    const Size legs = SizeOf(c.l->body, 0, down, rows.data()), top = SizeOf(c.l->body, 0, up, rows.data());
    Check("waist: the lower is below the plane, the upper above", legs.highest < top.highest - 30.0f && top.lowest > legs.lowest + 50.0f);
    Check("waist: it packs into the game's layout", Packs(c.l->body, &table));
    Check("waist: a palette's room is left", !c.cutter.full());

    // Every cut from here in the pose the pieces have by then: bamboo.
    struct S {
        int role;
        Vec3 off, n;
    };
    const S strokes[] = {{ragdoll::kChest, V3(0, 0, 0.12f), V3(0.2f, 0.6f, 0.77f)}, {ragdoll::kThighL, V3(0, 0, -0.15f), V3(0.1f, 0, 1)},
                         {ragdoll::kForearmL, V3(0, 0, 0), V3(0, 1, 0.1f)},        {ragdoll::kNeck, V3(0, 0, 0.04f), V3(0.3f, 0, 0.95f)},
                         {ragdoll::kPelvis, V3(0, 0, 0), V3(1, 0.1f, 0.1f)},       {ragdoll::kChest, V3(0, 0.05f, 0), V3(0, 1, 0)},
                         {ragdoll::kUpperArmR, V3(0, -0.1f, 0), V3(0, 1, 0)},      {ragdoll::kThighR, V3(0, 0, -0.2f), V3(0, 0.3f, 1)}};
    int orders = 0, open = 0, closed = 0, torn = 0;
    double worst = 0.0;
    std::set<uint32_t> bare;
    for (const S& k : strokes) {
        for (int i = 0; i < 12; ++i) c.s->Step(1.0f / 90.0f);
        // The heaviest piece with flesh of the role.
        int slot = -1;
        for (int i = 0; i < pieces::kMostPieces; ++i) {
            const auto& p = c.s->at(i);
            if (p.used && p.role[k.role].own && (slot < 0 || p.mass > c.s->at(slot).mass)) slot = i;
        }
        Pose pose;
        c.s->GetPose(c.s->at(slot).id, &pose);
        for (const Order& o : c.Stroke(pose.bone[k.role].p + k.off, ragdoll::Unit(k.n))) {
            const double t1 = Now();
            Check("bamboo: applied", c.cutter.Apply(c.l->body, o, c.rig, &rep));
            c.cutter.Emit(&c.l->body);
            worst = std::fmax(worst, Now() - t1);
            ++orders;
            open += rep.Open();
            closed += rep.Closed();
            torn += rep.byRole;
        }
        const std::set<uint32_t> now = c.Ids();
        bool known = true;
        for (const uint32_t id : c.l->body.living) known = known && now.count(id);
        Check("bamboo: no piece of mesh the physics does not have", known);
        for (const uint32_t id : now) {
            if (std::find(c.l->body.living.begin(), c.l->body.living.end(), id) == c.l->body.living.end()) bare.insert(id);
        }
        Check("bamboo: it packs", Packs(c.l->body, &table));
    }
    const std::set<uint32_t> last = c.Ids();
    std::printf("  bamboo: %d cuts more, %zu pieces (%zu of the mesh), %d lines closed, %d open, %d torn by joints, %d rows, at most %.1f ms a cut\n",
                orders, last.size(), c.l->body.living.size(), closed, open, torn, table.end(), worst);
    // The test man's legs hang on one joint each: a shin of his physics may have no skin of its own.
    Check("bamboo: many pieces", orders >= 6 && last.size() >= 8 && c.l->body.living.size() + 2 >= last.size());
    Check("bamboo: nothing open", open == 0);
    // No skin stretches from piece to piece: in his bind pose the parts still make him up.
    std::vector<float> rest(kAll * 12, 0.0f);
    for (int j = 0; j < kAll; ++j) rest[static_cast<size_t>(j) * 12] = rest[static_cast<size_t>(j) * 12 + 5] = rest[static_cast<size_t>(j) * 12 + 10] = 1.0f;
    sum = 0.0;
    for (const uint32_t id : c.l->body.living) sum += SizeOf(c.l->body, 0, id, rest.data(), 90.0f).volume;
    auto fresh = LoadBody(1);
    const double all = SizeOf(fresh->body, 0, ~0u, rest.data(), 90.0f).volume;
    if (!Check("bamboo: put together again they are his whole volume", std::fabs(sum - all) < all * 0.03)) std::printf("  %g of %g\n", sum, all);

    // A cut's order for a piece the mesh does not have changes nothing.
    Order none = first[0];
    none.parent = 9999;
    const size_t living = c.l->body.living.size();
    Check("cutter: an order for nobody", c.cutter.Apply(c.l->body, none, c.rig, &rep) && rep.classes == 0);
    c.cutter.Emit(&c.l->body);
    Check("cutter: and nothing is changed", c.l->body.living.size() == living);
}

// Strokes that came while a cut was being made: all at once is the same as one by one.
void TestQueue() {
    Cutting a(1), b(1);
    Pose at;
    a.r->GetPose(&at);
    std::vector<Order> one, two;
    for (Cutting* c : {&a, &b}) {
        std::vector<Order>& list = c == &a ? one : two;
        for (const float z : {1.12f, 1.30f, 0.6f}) {
            for (const Order& o : c->Stroke(V3(at.bone[0].p.x, at.bone[0].p.y, z), V3(0.05f, 0, 1))) list.push_back(o);
            for (int i = 0; i < 6; ++i) c->s->Step(1.0f / 90.0f);
        }
    }
    Check("queue: the same strokes", one.size() == two.size() && one.size() >= 3);
    Report rep;
    for (const Order& o : one) {
        a.cutter.Apply(a.l->body, o, a.rig, &rep);
        a.cutter.Emit(&a.l->body);
    }
    for (const Order& o : two) b.cutter.Apply(b.l->body, o, b.rig, &rep);
    b.cutter.Emit(&b.l->body);
    bool same = a.l->body.living.size() == b.l->body.living.size();
    for (size_t i = 0; i < a.l->body.cuts.size() && same; ++i) {
        same = a.l->body.cuts[i].added.size() == b.l->body.cuts[i].added.size() && a.l->body.cuts[i].pieces.size() == b.l->body.cuts[i].pieces.size();
    }
    Check("queue: made together or one by one, the same body", same);
    // Given up in the middle.
    Cutting c(1);
    static bool stop = true;
    c.cutter.cancelled = [](void*) { return stop; };
    const char* why = "";
    Check("cancel: a build is given up", !c.cutter.Build(&c.l->body, kAll, 1, &why) && !c.cutter.built());
}

void TestGround() {
    float h[kGrid * kGrid];
    for (int y = 0; y < kGrid; ++y) {
        for (int x = 0; x < kGrid; ++x) h[y * kGrid + x] = 500.0f + 10.0f * static_cast<float>(x);
    }
    ragdoll::Ground g;
    Check("ground: a slope", FieldOf(h, 1000.0f, 2000.0f, 50.0f, &g) && g.nx == kGrid && std::fabs(g.originX - 9.0f) < 1e-4f && std::fabs(g.originY - 19.0f) < 1e-4f &&
                                 std::fabs(g.cell - 0.5f) < 1e-5f && std::fabs(g.height[2] - 5.2f) < 1e-4f);
    h[12] = 660.0f;  // a man stands there
    h[3] = NAN;
    Check("ground: a man standing in it is a hole, filled by those beside it", FieldOf(h, 1000.0f, 2000.0f, 50.0f, &g) && std::fabs(g.height[12] - 5.2f) < 0.03f && std::fabs(g.height[3] - 5.3f) < 0.1f);
    for (float& v : h) v = NAN;
    h[0] = h[1] = h[5] = 500.0f;
    Check("ground: too few rays met it", !FieldOf(h, 0, 0, 50.0f, &g));
}

void TestImages() {
    Images im;
    for (int i = 0; i < 100; ++i) {
        pieces::BladeImage b;
        b.t = 10.0 + i / 90.0;
        b.ok = true;
        const float y = -1.0f + 0.08f * static_cast<float>(i - 80);
        b.hilt = V3(99.3f, 50.0f + y, 1.15f);
        b.tip = V3(100.6f, 50.0f + y, 1.15f);
        if (i >= 80) im.Add(0, b);
        else im.Add(1, b);
    }
    const auto r = Corpse(0.05f, V3(0, 0, 0));
    auto s = std::make_unique<pieces::Sliced>();
    s->Begin(*r);
    pieces::StrokeReader reader;
    im.Feed(10.0 + 99 / 90.0, V3(100, 50, 0), &reader);
    pieces::Verdict v[8];
    int cuts = 0;
    for (int b = 0; b < pieces::kBlades; ++b) {
        const int n = reader.ReadKill(b, s.get(), v, 8);
        for (int i = 0; i < n; ++i) cuts += v[i].result.why == pieces::Why::Cut ? 1 : 0;
    }
    Check("images: the stroke that killed him, from its beginning, cuts him where he stands in the world", cuts >= 1 && s->sliced());
}

// --- Room ---

Seat Lying(double start, double lastCut, float distance, bool behind = false) {
    Seat s;
    s.used = s.cut = s.asleep = s.idle = true;
    s.start = start;
    s.lastCut = lastCut;
    s.distance = distance;
    s.behind = behind;
    return s;
}
void TestRoom() {
    constexpr int kN = 14;
    Seat s[kN];
    const auto ask = [&](int open = kMostBodies) { return MakeRoom(s, kN, open, kMostInPieces); };
    Check("room: an empty field opens", ask().what == Do::Open);
    for (int i = 0; i < 4; ++i) s[i] = Lying(10.0 - i, 20.0 + i, 300.0f);
    Move m = ask();
    Check("room: four are open: the oldest that lies still settles", m.what == Do::Settle && m.who == 3);
    s[3].idle = false;
    Check("room: not one with a cut on its way", ask().what == Do::Settle && ask().who == 2);
    s[3].idle = true;
    s[1].cut = s[1].asleep = false;
    Check("room: a sleeper in pieces before one nobody has cut", ask().what == Do::Settle && ask().who == 3);
    for (Seat& e : s) e.asleep = false;
    Check("room: none lies still: the one nobody has cut gives his place up", ask().what == Do::GiveUp && ask().who == 1);
    s[1].cut = true;
    m = ask();
    Check("room: all in pieces and moving: it waits for the one longest without a cut", m.what == Do::Wait && m.who == 0);
    s[2].asleep = true;
    Check("room: the first to come to rest ends the wait", ask().what == Do::Settle && ask().who == 2);
    Check("room: fewer places in the file: they settle until it fits", ask(2).what == Do::Settle);

    // Eight: three open, five settled.
    for (Seat& e : s) e = Seat{};
    for (int i = 0; i < 8; ++i) s[i] = Lying(i, i, 400.0f + 10.0f * static_cast<float>(i), i == 3);
    for (int i = 0; i < 5; ++i) s[i].settled = true;
    Check("room: eight in all: one that settled is let go; all near: the one behind him", ask().what == Do::LetGo && ask().who == 3);
    s[1].distance = 1500.0f;
    Check("room: never one within 10 m while another is farther", ask().who == 1);
    s[2].distance = 4000.0f;
    Check("room: the farthest", ask().who == 2);
    s[0].distance = 1100.0f;
    s[0].behind = true;
    Check("room: one behind the player before a farther one in his sight", ask().who == 0);
    s[0].distance = NAN;
    Check("room: a place nobody knows counts as near", ask().who == 2);
    s[7].distance = 9000.0f;
    Check("room: an open one is never let go", ask().who == 2);

    // A long fight: every kill is cut, comes to rest, and one more comes.
    for (Seat& e : s) e = Seat{};
    int mostOpen = 0, mostAll = 0, opened = 0, letGo = 0;
    for (int kill = 0; kill < 40; ++kill) {
        for (int step = 0; step < 30; ++step) {
            const Move w = ask();
            if (w.what == Do::Settle) s[w.who].settled = true;
            if (w.what == Do::LetGo) s[w.who] = Seat{}, ++letGo;
            if (w.what == Do::Open || w.what == Do::Wait) {
                opened += w.what == Do::Open;
                break;
            }
        }
        for (Seat& e : s) {
            if (e.used) continue;
            e = Lying(kill, kill, 500.0f + 100.0f * static_cast<float>(kill % 7));
            break;
        }
        int open = 0, all = 0;
        for (const Seat& e : s) open += e.used && !e.settled, all += e.used;
        mostOpen = std::max(mostOpen, open);
        mostAll = std::max(mostAll, all);
    }
    Check("room: forty kills, every one opened, never over four open or eight in all",
          opened == 40 && mostOpen == kMostBodies && mostAll == kMostInPieces && letGo == 40 - kMostInPieces);
}

// A man is let go while our worker copies his meshes: his place is not used again before the worker is done with him.
void TestPlace() {
    struct Man2 {
        Place place;
        std::atomic<int> self{0};  // whose place it is
    } man;
    const auto useOf = [&] {
        slicedraw::Use u;
        u.context = &man;
        u.hold = slicedraw::Hold(&man.place.holds);
        return u;
    };
    Check("place: free at first", man.place.Free() && !man.place.In() && !man.place.Sweep());
    man.place.Take();
    man.self = 1;
    slicedraw::Use slot = useOf();  // the draw's
    Check("place: the draw holds him", man.place.holds == 1 && man.place.In());
    {
        slicedraw::Use copy = slot, other;
        other = copy;
        const slicedraw::Use moved = std::move(copy);
        Check("place: each copy counts once, a moved one is not two", man.place.holds == 3 && moved.context == &man);
    }
    Check("place: and none stays", man.place.holds == 1);

    std::mutex lock;
    std::condition_variable wake;
    std::deque<slicedraw::Hold> jobs;
    std::atomic<bool> copying{false}, copied{false}, stop{false};
    std::atomic<int> saw{0};
    std::thread worker([&] {
        for (;;) {
            slicedraw::Hold job;
            {
                std::unique_lock l(lock);
                wake.wait(l, [&] { return stop || !jobs.empty(); });
                if (stop) return;
                job = std::move(jobs.front());
                jobs.pop_front();
            }
            copying = true;
            while (!copied) std::this_thread::yield();  // the copy, as long as it likes
            saw = man.self.load();                      // prepare
            copying = false;
        }
    });
    {
        std::lock_guard l(lock);
        jobs.push_back(slot.hold);
    }
    wake.notify_one();
    while (!copying) std::this_thread::yield();
    Check("place: he is let go once", man.place.End() && !man.place.End() && !man.place.In());
    slot = slicedraw::Use{};  // Drop
    bool early = false;
    for (int i = 0; i < 1000; ++i) early = early || man.place.Sweep() || man.place.Free();
    Check("place: not used again while the copy runs, however long", !early && man.place.holds == 1);
    copied = true;
    while (man.place.holds != 0) std::this_thread::yield();
    Check("place: the worker still had the right man", saw == 1);
    Check("place: then it is free, once", man.place.Sweep() && man.place.Free() && !man.place.Sweep());
    {
        std::lock_guard l(lock);
        stop = true;
    }
    wake.notify_one();
    worker.join();
    // A job nobody ran.
    man.place.Take();
    jobs.push_back(slicedraw::Hold(&man.place.holds));
    man.place.End();
    Check("place: a job that waits holds him", !man.place.Sweep());
    jobs.clear();
    Check("place: one thrown away does not", man.place.Sweep());
}

// A body as large as the game's (the doc's four had 118,000 vertices and more in the finest class): what one open
// man's meshes hold in memory, and what giving them back costs.
void TestMemory() {
    const auto dense = [](int k) {
        std::vector<testbody::Source> body(6);
        const auto tube = [&](size_t i, float x, float y, float z, float x2, float y2, float z2, float r, const std::vector<int>& along, int around, int rings) {
            const float a[3] = {x, y, z}, b[3] = {x2, y2, z2};
            testbody::Tube(&body[i], a, b, r, along, around / k, rings / k);
        };
        tube(0, 0, 0, 80, 0, 0, 150, 17, {0, 1, 2}, 192, 200);
        tube(1, 0, 0, 152, 0, 0, 178, 9, {2, 3, 3}, 128, 120);
        for (int side = 0; side < 2; ++side) {
            const float y = side ? -1.0f : 1.0f;
            tube(2, 0, y * 22, 142, 0, y * 78, 138, 5, side ? std::vector<int>{7, 8, 9} : std::vector<int>{4, 5, 6}, 96, 120);
            tube(3, 0, y * 9, 79, 0, y * 11, 4, 7, {side ? 11 : 10, side ? 11 : 10}, 96, 120);
        }
        tube(4, 0, 0, 84, 0, 0, 120, 20, {0, 1}, 192, 80);
        tube(5, 0, 0, 60, 0, 0, 100, 23, {0, 1}, 192, 80);
        return body;
    };
    Cutting c(1);
    c.l = std::make_unique<Loaded>();
    std::vector<std::vector<testbody::Source>> classes = {dense(1), dense(2), dense(4)};
    for (auto& parts : classes) {
        for (auto& s : parts) s.Table();  // where its bytes are now
    }
    for (int k = 0; k < 3; ++k) AddClass(c.l.get(), k, classes[static_cast<size_t>(k)]);
    int lost = 0;
    slicedraw::Rebind(&c.l->body.parts, &lost);
    c.l->body.living = {0};
    c.l->body.joints = kAll;
    size_t vertices[3] = {}, triangles = 0, gpu = 0;
    for (size_t i = 0; i < c.l->body.parts.size(); ++i) {
        vertices[c.l->body.cls[i]] += c.l->body.parts[i].Vertices();
        triangles += c.l->body.raw[i].index.size() / 3;
    }
    meshcut::Scratch shared;
    auto cutter = std::make_shared<Cutter>();
    cutter->scratch = &shared;
    const char* why = "";
    double t = Now();
    const bool built = cutter->Build(&c.l->body, kAll, c.s->at(0).id, &why);
    const double build = Now() - t;
    if (!Check("memory: a body of the game's size is built", built)) return (void)std::printf("  %s\n", why);
    const double mb = 1.0 / 1048576.0;
    const double meshes0 = static_cast<double>(slicedraw::Held(c.l->body)) * mb, cutter0 = static_cast<double>(cutter->Bytes()) * mb;
    Pose at;
    c.r->GetPose(&at);
    Report rep;
    t = Now();
    for (const float up : {0.05f, 0.30f}) {
        for (const Order& o : c.Stroke(at.bone[ragdoll::kAbdomen].p + V3(0, 0, up), V3(0, 0.1f, 0.995f))) {
            Check("memory: cut", cutter->Apply(c.l->body, o, c.rig, &rep));
        }
        cutter->Emit(&c.l->body);
    }
    const double cut = (Now() - t) * 0.5;
    slicedraw::RowTable rows(4096);
    rows.Keep(c.l->body.living);
    for (const uint32_t id : c.l->body.living) {
        if (!rows.Find(id)) rows.Add(id, slicedraw::JointsOf(id, c.l->body.parts, c.l->body.cuts));
    }
    for (size_t i = 0; i < c.l->body.parts.size(); ++i) {
        slicedraw::Packed p;
        if (slicedraw::Pack(c.l->body.raw[i], c.l->body.parts[i], c.l->body.cuts[i], rows, &p, &why)) gpu += p.Bytes();
    }
    const double meshes = static_cast<double>(slicedraw::Held(c.l->body)) * mb, cutters = static_cast<double>(cutter->Bytes()) * mb,
                 scratch = static_cast<double>(shared.Bytes()) * mb;
    auto body = std::make_shared<slicedraw::Body>(std::move(c.l->body));
    t = Now();
    cutter.reset();
    body.reset();
    const double freed = Now() - t;
    std::printf("  memory: %zu/%zu/%zu vertices in three classes, %zu triangles: opened %.1f MB (the draw's %.1f, the cutter's %.1f); after two "
                "strokes %.1f MB (%.1f, %.1f); the worker's scratch, one for all, %.1f MB; the GPU %.1f MB; built in %.0f ms, %.0f ms a "
                "stroke; giving it back takes %.1f ms\n",
                vertices[0], vertices[1], vertices[2], triangles, meshes0 + cutter0, meshes0, cutter0, meshes + cutters, meshes, cutters, scratch,
                static_cast<double>(gpu) * mb, build, cut, freed);
    Check("memory: what is counted is there", meshes0 > 10.0 && cutter0 > 10.0 && meshes + cutters >= meshes0 + cutter0 - 1.0 && scratch > 1.0);
}

}  // namespace

int main() {
    TestRoom();
    TestPlace();
    TestMemory();
    TestWords();
    TestRig();
    TestFrames();
    TestCutter();
    TestQueue();
    TestGround();
    TestImages();
    std::printf("%s: %d checks, %d failures\n", g_failures ? "FAILED" : "slice_kill_selftest passed", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
