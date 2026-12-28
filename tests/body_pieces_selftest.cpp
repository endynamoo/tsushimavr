// Offline checks for a body cut into pieces (src/game/BodyPieces.h, docs/BODY-PIECES.md, 2026-12-22):
// 1. The solids: volume, centre and inertia of a capsule and of its parts, against the whole and by counting
//    points.
// 2. What a cut makes: masses, which roles go where, both halves of a thigh, limbs beside the cut left whole.
// 3. The moment of the cut: no joint moves, momentum and energy change by no more than the blade gives.
// 4. Bamboo: 12 cuts through a man standing, falling and lying; one limb again and again; a piece in the air.
// 5. 300 random strokes on random poses, read from the blade's images: nothing breaks, nothing sinks.
// 6. Rest: when everything sleeps, that it stays asleep, what wakes it. Slopes, steps, Mushin's clock.
// 7. The stroke: dropped images, a late image, jitter, pokes, scrapes, the flat, half-way in, two blades.
// 8. The budget and the time it takes: 5 men in 8 pieces each.
// `body_pieces_selftest dump <file>` writes the solids over time (docs/mesh-slicing/pieces.png).

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

#include "game/BodyPieces.h"

using namespace tsv::pieces;
using namespace tsv::ragdoll;
using tsv::pieces::Section;

namespace {

int g_checks = 0, g_failures = 0;
bool Check(const char* name, bool ok, const char* which = "") {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL: %s %s\n", name, which);
    }
    return ok;
}
bool CheckLess(const char* name, double v, double most) {
    const bool ok = Check(name, v <= most);
    if (!ok) std::printf("      %g, at most %g\n", v, most);
    return ok;
}

struct Random {
    uint32_t s;
    float operator()(float lo, float hi) {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return lo + (hi - lo) * static_cast<float>(s & 0xFFFFFF) / 16777216.0f;
    }
};

// As kill_shape_selftest's: at the origin, facing +X, left +Y.
Pose Man(bool fight) {
    Vec3 at[kRoles] = {V3(0, 0, 1.00f),      V3(0, 0, 1.10f),      V3(0, 0, 1.30f),      V3(0, 0, 1.50f),
                       V3(0, 0, 1.62f),      V3(0, 0.20f, 1.45f),  V3(0, 0.22f, 1.16f),  V3(0, 0.23f, 0.92f),
                       V3(0, -0.20f, 1.45f), V3(0, -0.22f, 1.16f), V3(0, -0.23f, 0.92f), V3(0, 0.09f, 0.95f),
                       V3(0.01f, 0.09f, 0.52f), V3(0, 0.09f, 0.09f), V3(0, -0.09f, 0.95f),
                       V3(0.01f, -0.09f, 0.52f), V3(0, -0.09f, 0.09f)};
    if (fight) {
        for (int r = 0; r <= kHandR; ++r) at[r] = at[r] + V3(0, 0, -0.08f);
        at[kForearmL] = V3(0.16f, 0.24f, 1.14f);
        at[kHandL] = V3(0.36f, 0.12f, 1.22f);
        at[kForearmR] = V3(0.10f, -0.26f, 1.12f);
        at[kHandR] = V3(0.33f, -0.16f, 1.16f);
        at[kThighL] = V3(0, 0.09f, 0.87f);
        at[kShinL] = V3(0.24f, 0.11f, 0.51f);
        at[kFootL] = V3(0.24f, 0.12f, 0.09f);
        at[kThighR] = V3(0, -0.09f, 0.87f);
        at[kShinR] = V3(-0.02f, -0.13f, 0.44f);
        at[kFootR] = V3(-0.26f, -0.15f, 0.09f);
    }
    Pose p;
    for (int r = 0; r < kRoles; ++r) {
        p.bone[r].p = at[r];
        p.bone[r].q = AxisAngle(V3(0.3f + 0.1f * r, -0.7f, 0.2f * (r % 3) + 0.1f), 0.4f + 0.37f * r);
        p.valid |= 1u << r;
    }
    return p;
}

Config RagdollConfig() {
    Config c;
    c.gravity = V3(0, 0, -13.0f);
    return c;
}
// A ragdoll that has run for `seconds` after a throw.
std::unique_ptr<Ragdoll> Corpse(bool fight, float seconds, Vec3 thrown, const Ground& g = Ground{}) {
    auto r = std::make_unique<Ragdoll>();
    r->Init(Man(fight), nullptr, 0.0f, RagdollConfig(), g);
    for (int i = 0; i < kBodies; ++i) r->body(i).v = thrown;
    for (float t = 0.0f; t < seconds; t += 1.0f / 90.0f) r->Step(1.0f / 90.0f);
    return r;
}
std::unique_ptr<Sliced> Take(const Ragdoll& r, const Ground& g = Ground{}, const Tuning& t = {}) {
    auto s = std::make_unique<Sliced>();
    Check("begins", s->Begin(r, t));
    s->SetGround(g);
    return s;
}
// Without the swing's throw: what is left is the blade's push and pairs that cancel, which can be counted.
Tuning Calm() {
    Tuning t;
    t.swing = t.lift = 0.0f;
    return t;
}
uint32_t First(const Sliced& s) {
    for (int i = 0; i < kMostPieces; ++i) {
        if (s.at(i).used) return s.at(i).id;
    }
    return 0;
}
CutOrder Plane(uint32_t piece, Vec3 at, Vec3 n, Vec3 way, float speed = 8.0f) {
    CutOrder o;
    o.piece = piece;
    o.point = at;
    o.normal = n;
    o.way = way;
    o.speed = speed;
    return o;
}
// Every piece the plane goes through.
int CutAll(Sliced* s, Vec3 at, Vec3 n, Vec3 way, float speed, int why[10] = nullptr) {
    std::vector<uint32_t> ids;
    for (int i = 0; i < kMostPieces; ++i) {
        if (s->at(i).used) ids.push_back(s->at(i).id);
    }
    int cuts = 0;
    for (const uint32_t id : ids) {
        const CutResult r = s->Cut(Plane(id, at, n, way, speed));
        cuts += r.why == Why::Cut ? 1 : 0;
        if (why) ++why[static_cast<int>(r.why)];
    }
    return cuts;
}

struct Watch {
    float deepest = 0.0f, gap = 0.0f, fastest = 0.0f, rise = 0.0f, far = 0.0f;
    float asleepAt = -1.0f;
    int frozen = 0;
};
// The lowest a solid's points are under the ground.
float Sunk(const Sliced& s, const Ground& g) {
    float deep = 0.0f;
    for (int i = 0; i < kMostCells; ++i) {
        const Sliced::Cell& c = s.cell(i);
        if (!c.used) continue;
        const Sliced::Rigid& r = s.rigid(c.rigid);
        for (int k = 0; k < c.hull.verts; ++k) {
            const Vec3 p = r.x + Rotate(r.q, c.hull.v[k]);
            float h;
            Vec3 n;
            if (g.At(p.x, p.y, &h, &n)) deep = std::fmax(deep, (h - p.z) * n.z);
        }
    }
    return deep;
}
Watch Run(Sliced* s, const Ground& g, float seconds, float dt = 1.0f / 90.0f) {
    Watch w;
    const float e0 = s->Energy();
    (void)e0;
    for (float t = 0.0f; t < seconds; t += dt) {
        s->Step(dt);
        w.gap = std::fmax(w.gap, s->stats().gap);
        w.deepest = std::fmax(w.deepest, Sunk(*s, g));
        for (int i = 0; i < kMostCells; ++i) {
            const Sliced::Rigid& r = s->rigid(i);
            if (!r.used) continue;
            w.fastest = std::fmax(w.fastest, Length(r.v));
            w.rise = std::fmax(w.rise, r.x.z);
            w.far = std::fmax(w.far, Length(V3(r.x.x, r.x.y, 0)));
        }
        w.frozen = s->stats().frozen;
        if (s->stats().awake == 0) {
            if (w.asleepAt < 0.0f) w.asleepAt = t;
        } else {
            w.asleepAt = -1.0f;
        }
    }
    return w;
}
float TotalMass(const Sliced& s) {
    float m = 0.0f;
    for (int i = 0; i < kMostPieces; ++i) m += s.at(i).used ? s.at(i).mass : 0.0f;
    return m;
}
// The most any role of any piece moved between two sets of poses (new pieces against their parent's).
float Moved(const Sliced& s, const CutResult& c, const Pose& before) {
    float most = 0.0f;
    for (int i = 0; i < c.count; ++i) {
        Pose p;
        if (!s.GetPose(c.piece[i], &p) || p.valid != kAllRoles) return 1e9f;
        for (int k = 0; k < kRoles; ++k) {
            most = std::fmax(most, Length(p.bone[k].p - before.bone[k].p));
            most = std::fmax(most, 0.3f * Length(RotationVector(p.bone[k].q * Conj(before.bone[k].q))));
        }
    }
    return most;
}

// --- 1. The solids -----------------------------------------------------------------------------------------

void Solids() {
    Hull h;
    CapsuleHull(V3(-0.2f, 0, 0), V3(0.2f, 0, 0), 0.1f, 8, &h);
    const Solid s = SolidOf(h);
    // An eight-sided prism and two pyramids.
    const float base = 8.0f * 0.5f * 0.01f * std::sin(kPi / 4.0f);
    Check("a capsule's volume", std::fabs(s.volume - base * (0.4f + 2.0f * 0.1f / 3.0f)) < 1e-6f);
    Check("its centre", Length(s.centre) < 1e-5f);
    Check("closed", h.verts - (h.first[h.faces] / 2) + h.faces == 2);

    Random rnd{77};
    float worstVolume = 0.0f, worstInertia = 0.0f, worstCount = 0.0f;
    int cuts = 0, most = 0, failed = 0;
    for (int run = 0; run < 400; ++run) {
        Hull now = h;
        for (int k = 0; k < 9; ++k) {
            const Solid whole = SolidOf(now);
            if (whole.volume < 2e-5f) break;
            const Vec3 n = Unit(V3(rnd(-1, 1), rnd(-1, 1), rnd(-1, 1)));
            const float d = Dot(n, whole.centre) + rnd(-0.03f, 0.03f);
            Hull a, b;
            Section sa, sb;
            float lo = 1e9f, hi = -1e9f;
            for (int i = 0; i < now.verts; ++i) {
                lo = std::fmin(lo, Dot(n, now.v[i]) - d);
                hi = std::fmax(hi, Dot(n, now.v[i]) - d);
            }
            if (lo > -0.002f || hi < 0.002f) continue;
            if (!ClipHull(now, n, d, 1.0f, &a, &sa) || !ClipHull(now, n, d, -1.0f, &b, &sb)) {
                ++failed;
                break;
            }
            ++cuts;
            most = std::max(most, std::max(a.verts, b.verts));
            const Solid x = SolidOf(a), y = SolidOf(b);
            worstVolume = std::fmax(worstVolume, std::fabs(x.volume + y.volume - whole.volume) / whole.volume);
            // The parts' inertia about the whole's centre is the whole's.
            float sum[6];
            for (int e = 0; e < 6; ++e) sum[e] = x.i[e] + y.i[e];
            AddOffset(sum, x.volume, x.centre - whole.centre);
            AddOffset(sum, y.volume, y.centre - whole.centre);
            const float scale = whole.i[0] + whole.i[1] + whole.i[2];
            for (int e = 0; e < 6; ++e) worstInertia = std::fmax(worstInertia, std::fabs(sum[e] - whole.i[e]) / scale);
            now = rnd(0, 1) < 0.5f ? a : b;
        }
        if (run % 40) continue;
        // By counting points.
        const Solid at = SolidOf(now);
        int in = 0;
        Vec3 c;
        const int n = 60000;
        for (int k = 0; k < n; ++k) {
            const Vec3 p = V3(rnd(-0.3f, 0.3f), rnd(-0.1f, 0.1f), rnd(-0.1f, 0.1f));
            bool inside = true;
            for (int f = 0; f < now.faces && inside; ++f) inside = Dot(now.normal[f], p) <= now.d[f];
            if (!inside) continue;
            ++in;
            c += p;
        }
        if (in < 400) continue;
        const float v = 0.6f * 0.2f * 0.2f * static_cast<float>(in) / static_cast<float>(n);
        worstCount = std::fmax(worstCount, std::fabs(v - at.volume) / at.volume * std::sqrt(static_cast<float>(in)));
        CheckLess("the centre, by counting points", Length(c * (1.0f / in) - at.centre), 0.006);
    }
    CheckLess("two parts are the whole (volume)", worstVolume, 2e-3);
    CheckLess("two parts are the whole (inertia)", worstInertia, 2e-3);
    CheckLess("the volume, by counting points (in standard deviations)", worstCount, 5.0);
    Check("the hull takes every cut", failed == 0);
    std::printf("solids: %d random cuts, up to 9 deep; at most %d points; volume off by %.1e, inertia by %.1e\n", cuts, most,
                worstVolume, worstInertia);
}

// --- 2 and 3. What a cut makes, and its moment -----------------------------------------------------------------

struct Case {
    const char* name;
    Vec3 at, n, way;
    int pieces;
};

void Cuts() {
    const Case cases[] = {
        {"the waist", V3(0, 0, 1.18f), V3(0, 0, 1), V3(0, 1, 0), 0},
        {"shoulder to hip", V3(0, 0, 1.22f), V3(0, 0.7f, 0.7f), V3(0, 0.7f, -0.7f), 0},
        {"the neck", V3(0, 0, 1.55f), V3(0, 0, 1), V3(0, 1, 0), 2},
        {"both thighs", V3(0, 0, 0.72f), V3(0, 0, 1), V3(0, 1, 0), 3},
        {"head to groin", V3(0, 0, 1.2f), V3(0, 1, 0), V3(0, 0, -1), 2},
        {"both shins", V3(0, 0, 0.3f), V3(0, 0, 1), V3(0, 1, 0), 3},
    };
    for (const Case& c : cases) {
        const auto r = Corpse(false, 0.05f, V3(0.5f, 0.2f, 0));
        auto s = Take(*r, Ground{}, Calm());
        Pose ragPose, before;
        r->GetPose(&ragPose);
        s->GetPose(First(*s), &before);
        float hand = 0.0f;
        for (int k = 0; k < kRoles; ++k) hand = std::fmax(hand, Length(ragPose.bone[k].p - before.bone[k].p));
        CheckLess("taken over from the ragdoll without a move (m)", hand, 1e-4);
        const float mass = TotalMass(*s), energy = s->Energy();
        const Vec3 momentum = s->Momentum();
        const CutResult cut = s->Cut(Plane(First(*s), c.at, c.n, c.way));
        if (!Check("cut", cut.why == Why::Cut, c.name)) {
            std::printf("      %s\n", WhyName(cut.why));
            continue;
        }
        if (c.pieces) Check("so many pieces", cut.count == c.pieces, c.name);
        CheckLess("no joint moves at the cut (m)", Moved(*s, cut, before), 1e-4);
        CheckLess("no weight is lost", std::fabs(TotalMass(*s) - mass), 0.01);
        const float dp = Length(s->Momentum() - momentum), de = s->Energy() - energy;
        // The blade's own push for each piece, and the turn of the standing one about its feet.
        // (The ground holds the standing part, so this is more than the blade's own: see Free.)
        CheckLess("the momentum it gives (N s)", dp, 95.0);
        CheckLess("the energy it gives (J)", de, 75.0);
        Check("it takes none", de > -25.0f, c.name);
        std::printf("cut: %-16s %d pieces (", c.name, cut.count);
        for (int i = 0; i < cut.count; ++i) std::printf("%s%.1f", i ? ", " : "", s->at(s->SlotOf(cut.piece[i])).mass);
        std::printf(" kg); %.0f cm2; momentum %+.1f N s, energy %+.1f J\n", cut.area * 1e4f, dp, de);
        // One image later: only as far as it moves.
        Pose first[kMostPieces];
        for (int i = 0; i < cut.count; ++i) s->GetPose(cut.piece[i], &first[i]);
        s->Step(1.0f / 90.0f);
        float jump = 0.0f;
        for (int i = 0; i < cut.count; ++i) {
            Pose p;
            s->GetPose(cut.piece[i], &p);
            const uint32_t own = s->OwnRoles(cut.piece[i]);
            for (int k = 0; k < kRoles; ++k) {
                if ((own >> k) & 1u) jump = std::fmax(jump, Length(p.bone[k].p - first[i].bone[k].p));
            }
        }
        CheckLess("nothing jumps in the next image (m)", jump, 0.08);
    }

    // Who has what.
    const auto r = Corpse(false, 0.0f, Vec3{});
    {
        auto s = Take(*r);
        const CutResult c = s->Cut(Plane(First(*s), V3(0, 0, 0.72f), V3(0, 0, 1), V3(0, 1, 0)));
        const uint32_t trunk = c.pieceOf[1][kThighL], left = c.pieceOf[0][kThighL], right = c.pieceOf[0][kThighR];
        Check("the two legs are two pieces", left != right && left != trunk && right != trunk && trunk);
        Check("both halves have the thigh", (s->OwnRoles(trunk) >> kThighL) & (s->OwnRoles(left) >> kThighL) & 1u);
        Check("the shin goes with the lower", !((s->OwnRoles(trunk) >> kShinL) & 1u) && ((s->OwnRoles(left) >> kShinL) & 1u));
        Check("the skin above of a shin's joint stays above", c.pieceOf[1][kShinL] == trunk);
        Check("only the thighs' skin is divided", c.cutRoles == ((1u << kThighL) | (1u << kThighR)));
        Check("the record keeps the plane and the pose", s->Records() == 1 && s->record(0).pose.valid == kAllRoles);
        Pose p;
        s->GetPose(left, &p);
        const float knee = Length(p.bone[kThighL].p - p.bone[kShinL].p);
        Run(s.get(), Ground{}, 2.0f);
        s->GetPose(left, &p);
        CheckLess("a carried joint keeps its place on the piece (m)", std::fabs(Length(p.bone[kPelvis].p - p.bone[kThighL].p) - 0.103f), 0.03);
        CheckLess("the knee is still a knee (m)", std::fabs(Length(p.bone[kThighL].p - p.bone[kShinL].p) - knee), 0.005);
    }
    {
        // Only the arm was swept: the plane goes through the trunk too, and leaves it whole.
        auto s = Take(*r);
        CutOrder o = Plane(First(*s), V3(0, 0.21f, 1.3f), V3(0, 0, 1), V3(1, 0, 0));
        o.cells[0] = 1ull << kBUpperArmL;
        o.cells[1] = 0;
        const CutResult c = s->Cut(o);
        Check("the arm comes off, the trunk beside it stays whole", c.why == Why::Cut && c.count == 2 &&
              c.pieceOf[0][kPelvis] == c.pieceOf[1][kPelvis] && c.pieceOf[0][kUpperArmL] != c.pieceOf[1][kUpperArmL]);
        Check("only the arm's skin is divided", c.cutRoles == 1u << kUpperArmL);
        Check("a light arm is limp or solid by its weight", s->at(s->SlotOf(c.piece[1])).lump == (s->at(s->SlotOf(c.piece[1])).mass < s->tuning().lump));
        // Half the chest swept and nothing else: it still hangs together.
        o = Plane(c.piece[0], V3(0, 0, 1.4f), V3(0, 1, 0), V3(0, 0, -1));
        o.cells[0] = 1ull << kBChest;
        Check("a cut that parts nothing is none", s->Cut(o).why == Why::Joined);
        Check("a plane beside him is none", s->Cut(Plane(c.piece[0], V3(3, 0, 1), V3(1, 0, 0), V3(0, 1, 0))).why == Why::Shallow);
        Check("no such piece", s->Cut(Plane(9999, V3(0, 0, 1), V3(1, 0, 0), V3(0, 1, 0))).why == Why::Gone);
        const float nan = std::nanf("");
        Check("a bad plane is refused", s->Cut(Plane(c.piece[0], V3(nan, 0, 1), V3(1, 0, 0), V3(0, 1, 0))).why == Why::Gone);
    }
    {
        // The geometry track's numbers.
        auto s = Take(*r);
        const CutResult c = s->Cut(Plane(First(*s), V3(0, 0, 1.55f), V3(0, 0, 1), V3(0, 1, 0)));
        const int slot = s->SlotOf(c.piece[1]);
        MeshSolid m;
        m.volume = 0.006f;
        m.centre = s->at(slot).centre + V3(0.01f, 0, 0.02f);
        m.i[0] = m.i[1] = m.i[2] = 0.006f * 0.008f;
        Pose a, b;
        s->GetPose(c.piece[1], &a);
        Check("the mesh's volume is taken", s->SetSolid(c.piece[1], m, 1000.0f) && std::fabs(s->at(slot).mass - 6.0f) < 0.01f);
        s->GetPose(c.piece[1], &b);
        float off = 0.0f;
        for (int k = 0; k < kRoles; ++k) off = std::fmax(off, Length(a.bone[k].p - b.bone[k].p));
        CheckLess("and moves nothing (m)", off, 1e-5);
        CheckLess("its centre is the mesh's (m)", Length(s->at(slot).centre - m.centre), 1e-4);
        m.volume = 5.0f;
        Check("a broken mesh's is not", !s->SetSolid(c.piece[1], m, 1000.0f));
        Run(s.get(), Ground{}, 3.0f);
    }
}

// In the air, where only the blade can give him anything: its own push for each piece, along its way, and
// the rest in pairs that cancel.
void Free() {
    Random rnd{8};
    float worst = 0.0f, across = 0.0f, spin = 0.0f, energy = 0.0f;
    int cuts = 0;
    for (int i = 0; i < 40; ++i) {
        const auto r = Corpse(i % 2 == 0, 0.0f, V3(rnd(-2, 2), rnd(-2, 2), 1));
        auto s = Take(*r, Ground::Flat(-5.0f), Calm());
        const Vec3 n = Unit(V3(rnd(-1, 1), rnd(-1, 1), rnd(-1, 1)));
        const Vec3 way = Unit(Flatten(V3(rnd(-1, 1), rnd(-1, 1), rnd(-1, 1)), n));
        const float speed = rnd(3, 15);
        const Vec3 was = s->Momentum();
        const float e = s->Energy();
        const CutResult c = s->Cut(Plane(First(*s), V3(0, 0, rnd(0.6f, 1.5f)), n, way, speed));
        if (c.why != Why::Cut) continue;
        ++cuts;
        const Vec3 d = s->Momentum() - was;
        worst = std::fmax(worst, Dot(d, way) / (s->tuning().push * speed * c.count));
        across = std::fmax(across, Length(Flatten(d, way)));
        energy = std::fmax(energy, s->Energy() - e);
        for (int k = 0; k < kMostCells; ++k) spin = std::fmax(spin, s->rigid(k).used ? Length(s->rigid(k).w) : 0.0f);
    }
    Check("cuts in the air", cuts > 25);
    CheckLess("no more momentum than the blade's push, a piece", worst, 1.001);
    CheckLess("none across its way (N s)", across, 2.5);
    CheckLess("energy, less than the blade's own at 15 m/s (J)", energy, 135.0);
    CheckLess("spin (rad/s)", spin, 6.01);
    std::printf("free: %d cuts in the air: at most %.2f of the blade's push a piece, %.2f N s across it, %.0f J, %.1f rad/s\n", cuts, worst,
                across, energy, spin);
}

// --- 4. Bamboo --------------------------------------------------------------------------------------------------

// The middle, the lowest and the highest of all of him.
// What is cut off goes the swing's way, with its force: from the left, the right, below and above, slow and fast.
void Thrown() {
    const auto r = Corpse(false, 0.0f, Vec3{});
    // The piece's speed right after a cut, and how far it is when it lies.
    struct Out {
        Vec3 v;
        float far_ = 0.0f, spin = 0.0f, mass = 0.0f, low = 1e9f;
    };
    const auto hit = [&](Vec3 at, Vec3 n, Vec3 way, float speed, bool heavy, Vec3 eye, uint64_t only, float mostFar) {
        Tuning t;
        t.swingFar = mostFar;
        auto s = Take(*r, Ground{}, t);
        s->SetEye(eye);
        CutOrder o = Plane(First(*s), at, n, way, speed);
        if (only) o.cells[0] = only, o.cells[1] = 0;
        const CutResult c = s->Cut(o);
        Out out;
        if (!Check("swing: it cuts", c.why == Why::Cut && c.count >= 2)) return out;
        const int slot = s->SlotOf(c.piece[heavy ? 0 : c.count - 1]);
        const Vec3 from = s->at(slot).centre;
        float mass = 0.0f;
        for (int k = 0; k < kMostCells; ++k) {
            const auto& g = s->rigid(k);
            if (!g.used || g.piece != slot) continue;
            out.v += g.v * g.mass;
            out.spin = std::fmax(out.spin, Length(g.w));
            mass += g.mass;
        }
        out.v = out.v * (1.0f / mass);
        out.mass = mass;
        for (int i = 0; i < 270; ++i) {
            s->Step(1.0f / 90.0f);
            out.low = std::fmin(out.low, s->at(slot).centre.z);
        }
        out.far_ = std::hypot(s->at(slot).centre.x - from.x, s->at(slot).centre.y - from.y);
        return out;
    };
    const Vec3 none = V3(NAN, NAN, NAN), neck = V3(0, 0, 1.55f), up = V3(0, 0, 1);
    const Vec3 ways[] = {V3(0, 1, 0), V3(0, -1, 0), V3(1, 0, 0), V3(-1, 0, 0), Unit(V3(0.5f, 0.5f, 0))};
    for (const Vec3& way : ways) {
        const Out o = hit(neck, up, way, 18.0f, false, none, 0, 3.5f);
        const Vec3 flat = V3(o.v.x, o.v.y, 0);
        Check("swing: a head goes the blade's way", Dot(Unit(flat), way) > 0.97f && Length(flat) > 2.0f);
        Check("swing: and up", o.v.z > 1.0f);
        Check("swing: it lands within reach", o.far_ > 1.0f && o.far_ < 5.0f);
        Check("swing: not into the ground", o.low > 0.0f);
    }
    // From below and from above, through an upper arm's outside.
    const uint64_t arm = 1ull << kBUpperArmL;
    const Vec3 shoulder = V3(0, 0.21f, 1.3f);
    const Vec3 n = Unit(V3(0, 1, 0.2f));
    const Vec3 rise = Unit(Flatten(V3(0, 0, 1), n));
    const Out from = hit(shoulder, n, rise, 18.0f, false, none, arm, 3.5f), above = hit(shoulder, n, rise * -1.0f, 18.0f, false, none, arm, 3.5f);
    Check("swing: from below it goes up", from.v.z > 2.5f);
    Check("swing: from above it goes down, and out from him", above.v.z < -0.5f && above.v.y > 0.8f && from.v.z > above.v.z + 3.0f);
    // The swing's force.
    float last = 0.0f;
    for (const float speed : {3.0f, 8.0f, 14.0f, 22.0f}) {
        const Out o = hit(neck, up, V3(0, 1, 0), speed, false, none, 0, 10.0f);
        Check("swing: a faster one throws it faster", Length(o.v) > last + 0.3f);
        if (speed < 4.0f) Check("swing: a weak cut stays weak", Length(o.v) < 2.2f);
        last = Length(o.v);
    }
    // Light and heavy: a hand, a head, the upper half.
    const Pose p = [&] {
        Pose q;
        r->GetPose(&q);
        return q;
    }();
    const Vec3 wrist = p.bone[kForearmL].p + (p.bone[kHandL].p - p.bone[kForearmL].p) * 0.8f, along = Unit(p.bone[kHandL].p - p.bone[kForearmL].p);
    const Out hand = hit(wrist, along, Unit(Flatten(V3(1, 0, 0), along)), 18.0f, false, none, 1ull << kBForearmL, 10.0f);
    const Out head = hit(neck, up, V3(1, 0, 0), 18.0f, false, none, 0, 10.0f), half = hit(V3(0, 0, 1.18f), up, V3(1, 0, 0), 18.0f, false, none, 0, 10.0f);
    Check("swing: a hand flies farther than a head, a head than half a man", hand.mass < head.mass && head.mass < half.mass && Length(hand.v) > Length(head.v) &&
                                                                                 Length(head.v) > Length(half.v) + 0.5f && hand.far_ > half.far_ && head.far_ > half.far_);
    Check("swing: half a man goes over with force", half.v.x > 1.2f);
    CheckLess("swing: no spin past its bound (rad/s)", std::fmax(std::fmax(hand.spin, head.spin), half.spin), Tuning{}.spinMost + 0.01f);
    Check("swing: it spins", head.spin > 1.0f);
    // The player stands where it would go.
    const Out face = hit(neck, up, V3(1, 0, 0), 18.0f, false, V3(1.2f, 0.05f, 1.6f), 0, 3.5f), beside = hit(neck, up, V3(0, 1, 0), 18.0f, false, V3(1.2f, 0.05f, 1.6f), 0, 3.5f);
    Check("swing: never into the player's face", face.v.x < 0.05f && face.v.z > 0.5f);
    Check("swing: past him it may", beside.v.y > 2.0f);
    std::printf("swing at 18 m/s: a hand of %.1f kg %.1f m/s and %.1f m, a head of %.1f kg %.1f m/s and %.1f m, the upper half of %.1f kg %.1f m/s and %.1f m\n", hand.mass,
                Length(hand.v), hand.far_, head.mass, Length(head.v), head.far_, half.mass, Length(half.v), half.far_);
}

void Extent(const Sliced& s, Vec3 way, float* lo, float* hi) {
    *lo = 1e9f;
    *hi = -1e9f;
    for (int i = 0; i < kMostCells; ++i) {
        const Sliced::Cell& c = s.cell(i);
        if (!c.used) continue;
        const Sliced::Rigid& r = s.rigid(c.rigid);
        for (int k = 0; k < c.hull.verts; ++k) {
            const float d = Dot(way, r.x + Rotate(r.q, c.hull.v[k]));
            *lo = std::fmin(*lo, d);
            *hi = std::fmax(*hi, d);
        }
    }
}

void Rested(const char* name, Sliced* s, const Ground& g, float within, float more = 0.0f) {
    const Watch w = Run(s, g, within + 1.0f + more);
    int why = 0;
    for (int i = 0; i < kMostPieces; ++i) why += s->at(i).used && !s->at(i).asleep ? 1 : 0;
    Check("no piece went bad", w.frozen == 0, name);
    Check("all asleep", why == 0, name);
    CheckLess("asleep in time (s)", w.asleepAt < 0.0f ? 99.0f : w.asleepAt, within);
    CheckLess("nothing under the ground (m)", w.deepest, 0.045);
    CheckLess("at rest on it (m)", Sunk(*s, g), 0.012);
    CheckLess("no joint torn open (m)", w.gap, 0.03);
    CheckLess("nothing flies (m/s)", w.fastest, 9.01);
    CheckLess("nothing goes up (m)", w.rise, 2.3);
    std::printf("%-26s %2d pieces, asleep at %.1f s; deepest %.1f cm (at rest %.1f), joints %.1f cm, fastest %.1f m/s, farthest %.1f m\n",
                name, s->Pieces(), w.asleepAt, w.deepest * 100, Sunk(*s, g) * 100, w.gap * 100, w.fastest, w.far);
}

void Bamboo() {
    const Ground flat;
    {
        // Standing: from the top down, one every 0.12 s, as fast as a hand does it.
        const auto r = Corpse(false, 0.02f, Vec3{});
        auto s = Take(*r);
        int cuts = 0, why[10] = {};
        Random rnd{5};
        for (int i = 0; i < 12; ++i) {
            float lo, hi;
            Extent(*s, V3(0, 0, 1), &lo, &hi);
            const float z = lo + (hi - lo) * (0.92f - 0.075f * i);
            const Vec3 n = Unit(V3(rnd(-0.3f, 0.3f), rnd(-0.3f, 0.3f), 1));
            const Vec3 way = i % 2 ? V3(0, 1, 0) : V3(0, -1, 0);
            cuts += CutAll(s.get(), V3(0, 0, z), n, way, 8.0f, why) > 0 ? 1 : 0;
            Run(s.get(), flat, 0.12f);
        }
        Check("12 bamboo cuts, standing", cuts >= 11);
        std::printf("bamboo: %d of 12 strokes cut; %d cuts, %d too small, %d joined, %d at the limit\n", cuts, why[0],
                    why[static_cast<int>(Why::Small)], why[static_cast<int>(Why::Joined)], why[static_cast<int>(Why::Full)]);
        Rested("bamboo, standing", s.get(), flat, 7.0f);
    }
    {
        // Falling: thrown back, a stroke every 0.1 s from any side.
        const auto r = Corpse(true, 0.05f, V3(-2, 0, 1.5f));
        auto s = Take(*r);
        Random rnd{11};
        int cuts = 0;
        for (int i = 0; i < 12; ++i) {
            const int k = static_cast<int>(rnd(0, 11.99f));
            Vec3 at;
            for (int c = 0, seen = 0; c < kMostCells; ++c) {
                if (s->cell(c).used && seen++ <= k) at = s->rigid(s->cell(c).rigid).x;
            }
            const Vec3 n = Unit(V3(rnd(-1, 1), rnd(-1, 1), rnd(-1, 1)));
            cuts += CutAll(s.get(), at, n, Perpendicular(n), rnd(4, 14)) > 0 ? 1 : 0;
            Run(s.get(), flat, 0.1f);
        }
        Check("12 cuts, falling", cuts >= 11);
        Rested("12 cuts, falling", s.get(), flat, 7.0f);
    }
    {
        // Lying: across his length.
        const auto r = Corpse(false, 4.0f, V3(-1.0f, 0, 0));
        auto s = Take(*r);
        Pose p;
        s->GetPose(First(*s), &p);
        const Vec3 head = p.bone[kHead].p, foot = (p.bone[kFootL].p + p.bone[kFootR].p) * 0.5f;
        const Vec3 along = Unit(V3(head.x - foot.x, head.y - foot.y, 0));
        int cuts = 0;
        float kicked = 0.0f;
        for (int i = 0; i < 12; ++i) {
            float lo, hi;
            Extent(*s, along, &lo, &hi);
            const float d = lo + (hi - lo) * (0.07f + 0.075f * i);
            cuts += CutAll(s.get(), along * d + V3(0, 0, 0.1f), along, V3(0, 0, -1), 8.0f) > 0 ? 1 : 0;
            kicked = std::fmax(kicked, Run(s.get(), flat, 0.3f).fastest);
        }
        Check("12 cuts, lying", cuts >= 10);
        CheckLess("a lying piece is not kicked away (m/s)", kicked, 1.6);
        Rested("12 cuts, lying", s.get(), flat, 7.0f);
    }
    {
        // One leg again and again, each stroke through what is left of it.
        const auto r = Corpse(false, 0.0f, Vec3{});
        auto s = Take(*r);
        uint32_t id = First(*s);
        int cuts = 0;
        bool small = false;
        for (int i = 0; i < 14; ++i) {
            const float z = 0.80f - 0.05f * i;
            CutOrder o = Plane(id, V3(0, 0.09f, z), V3(0, 0.1f, 1), V3(1, 0, 0));
            o.cells[0] = o.cells[1] = 0;
            for (int c = 0; c < kMostCells; ++c) {
                const int b = s->cell(c).used ? s->cell(c).body : -1;
                if (b == kBThighL || b == kBShinL) o.cells[c >> 6] |= 1ull << (c & 63);
            }
            const CutResult c = s->Cut(o);
            small = small || c.why == Why::Small || c.why == Why::Joined || c.why == Why::Shallow;
            if (c.why != Why::Cut) continue;
            ++cuts;
            id = c.pieceOf[0][kFootL];
        }
        Check("one leg, cut again and again", cuts >= 8);
        std::printf("one leg: %d slices%s\n", cuts, small ? "; then too small" : "");
        Rested("one leg", s.get(), flat, 7.0f);
    }
    {
        // A forearm in the air, halved until it is too small.
        const auto r = Corpse(false, 0.0f, Vec3{});
        auto s = Take(*r);
        CutOrder o = Plane(First(*s), V3(0, 0.225f, 1.1f), V3(0, 0, 1), V3(1, 0, 0));
        o.cells[0] = 1ull << kBForearmL;
        o.cells[1] = 0;
        CutResult c = s->Cut(o);
        Check("the forearm is off", c.why == Why::Cut);
        uint32_t id = c.piece[1];
        int halves = 0;
        for (int i = 0; i < 8; ++i) {
            Run(s.get(), flat, 0.03f);
            const int slot = s->SlotOf(id);
            const Vec3 n = Unit(V3(0.3f * i, 0.2f, 1.0f));
            c = s->Cut(Plane(id, s->at(slot).centre, n, Perpendicular(n)));
            if (c.why != Why::Cut) break;
            Check("one solid", s->at(s->SlotOf(c.piece[0])).lump);
            id = c.piece[0];
            ++halves;
        }
        Check("a piece in the air is cut again", halves >= 2);
        Check("until it is too small", c.why == Why::Small);
        Rested("a forearm in the air", s.get(), flat, 7.0f);
    }
}

// --- 5. Random strokes ---------------------------------------------------------------------------------------------

// A swing: the blade (0.75 m) turning about a hand that moves too, through `at` half way.
struct Swing {
    Vec3 at, way, blade;   // where its middle passes, its way there, hilt to tip
    float speed = 8.0f;    // m/s at the middle
    float arc = 1.2f;      // rad over 1 m of way
    float length = 0.75f;
    float on = 0.5f;       // where along the blade it meets `at`
    float reach = 0.8f;    // m before and after
    Vec3 edge;             // 0: not told

    BladeImage At(float s, double t) const {  // s: m from the middle
        BladeImage b;
        const Vec3 axis = Unit(Cross(blade, way));
        const Quat q = AxisAngle(axis, arc * s);
        const Vec3 d = Rotate(q, Unit(blade));
        const Vec3 mid = at + way * s;
        b.hilt = mid - d * (length * on);
        b.tip = b.hilt + d * length;
        b.edge = Length(edge) > 0.5f ? Rotate(q, edge) : Vec3{};
        b.t = t;
        b.ok = true;
        return b;
    }
};
struct Told {
    int cuts = 0, others = 0;
    Why last = Why::Gone;
    Verdict v;       // the last cut, else the last
    int why[10] = {};
    double latest = 0.0;
};
// Plays it at `fps`; bit i of `drop` leaves image i out; the body moves too when `dt` > 0.
Told Play(StrokeReader* reader, int blade, const Swing& w, Sliced* s, double* clock, float fps = 90.0f, uint32_t drop = 0,
          bool step = false, float jitter = 0.0f, float phase = 0.0f) {
    Told told;
    Random rnd{99};
    int i = 0;
    for (float d = -w.reach + phase * w.speed / fps; d <= w.reach; d += w.speed / fps, ++i) {
        *clock += 1.0 / fps;
        if (step) s->Step(1.0f / fps);
        if ((drop >> (i & 31)) & 1u) continue;
        BladeImage b = w.At(d, *clock);
        if (jitter > 0.0f) {
            b.hilt += V3(rnd(-jitter, jitter), rnd(-jitter, jitter), rnd(-jitter, jitter));
            b.tip += V3(rnd(-jitter, jitter), rnd(-jitter, jitter), rnd(-jitter, jitter));
        }
        reader->Feed(blade, b);
        Verdict v[16];
        const int n = reader->Read(blade, s, v, 16);
        for (int k = 0; k < n; ++k) {
            ++told.why[static_cast<int>(v[k].why)];
            if (v[k].why == Why::Cut) {
                ++told.cuts;
                told.latest = *clock;
            } else {
                ++told.others;
            }
            if (v[k].why == Why::Cut || !told.cuts) {
                told.last = v[k].why;
                told.v = v[k];
            }
        }
    }
    return told;
}
BladeImage Nothing() { return BladeImage{}; }
// Whether one piece has both.
bool Same(const Sliced& s, Role a, Role b) {
    for (int i = 0; i < kMostPieces; ++i) {
        if (s.at(i).used && s.at(i).role[a].own && s.at(i).role[b].own) return true;
    }
    return false;
}

void RandomStrokes() {
    Random rnd{2024};
    int strokes = 0, cut = 0, full = 0, refused[10] = {};
    float worstSleep = 0.0f, worstDeep = 0.0f, worstRest = 0.0f, worstGap = 0.0f, fastest = 0.0f, highest = 0.0f, worstMass = 0.0f,
          pop = 0.0f;
    int most = 0, late = 0, frozen = 0;
    for (int man = 0; man < 30; ++man) {
        const bool lying = man % 3 == 2;
        const auto r = Corpse(man % 2 == 0, lying ? 3.0f : rnd(0.0f, 0.5f), V3(rnd(-2, 2), rnd(-2, 2), rnd(0, 1.5f)));
        auto s = Take(*r);
        StrokeReader reader;
        double clock = 5.0;
        const float mass = TotalMass(*s);
        for (int k = 0; k < 10; ++k) {
            // At a random piece's solid, from a random side, 3 to 14 m/s.
            int pick = static_cast<int>(rnd(0, 0.999f) * s->stats().rigids);
            if (!s->sliced()) pick = static_cast<int>(rnd(0, 11.99f));
            Vec3 at;
            for (int c = 0; c < kMostCells; ++c) {
                if (s->rigid(c).used && pick-- == 0) at = s->rigid(c).x;
            }
            Swing w;
            w.at = at;
            w.blade = Unit(V3(rnd(-1, 1), rnd(-1, 1), rnd(-0.6f, 0.6f)));
            w.way = Unit(Flatten(V3(rnd(-1, 1), rnd(-1, 1), rnd(-1, 0.6f)), w.blade));
            w.speed = rnd(3, 14);
            w.arc = rnd(0, 1.8f);
            w.on = rnd(0.35f, 0.75f);
            for (int b = 0; b < 2; ++b) reader.Feed(b, Nothing());
            const Told t = Play(&reader, 0, w, s.get(), &clock, man % 4 == 1 ? 72.0f : 90.0f, man % 5 == 3 ? 0x24924924u : 0u, true);
            ++strokes;
            cut += t.cuts > 0 ? 1 : 0;
            for (int e = 0; e < 10; ++e) refused[e] += t.why[e];
            full += t.why[static_cast<int>(Why::Full)];
            pop = std::fmax(pop, 0.0f);
            const Watch g = Run(s.get(), Ground{}, rnd(0.0f, 0.4f));
            worstDeep = std::fmax(worstDeep, g.deepest);
            worstGap = std::fmax(worstGap, g.gap);
            fastest = std::fmax(fastest, g.fastest);
            highest = std::fmax(highest, g.rise);
        }
        if (!s->sliced()) continue;
        const Watch g = Run(s.get(), Ground{}, 8.0f);
        most = std::max(most, s->Pieces());
        frozen += g.frozen;
        if (g.asleepAt < 0.0f || g.asleepAt > 7.0f) {
            ++late;
            std::printf("      man %d: awake", man);
            for (int i = 0; i < kMostPieces; ++i) {
                const Sliced::Piece& p = s->at(i);
                if (p.used && !p.asleep) {
                    std::printf(" [%.1f kg at %.2f %.2f %.2f, for %.1f s, touching %d]", p.mass, p.centre.x, p.centre.y, p.centre.z, p.awakeFor, p.touching);
                }
            }
            std::printf("; asleep at %.1f\n", g.asleepAt);
        }
        worstSleep = std::fmax(worstSleep, g.asleepAt < 0.0f ? 99.0f : g.asleepAt);
        worstDeep = std::fmax(worstDeep, g.deepest);
        worstRest = std::fmax(worstRest, Sunk(*s, Ground{}));
        worstGap = std::fmax(worstGap, g.gap);
        fastest = std::fmax(fastest, g.fastest);
        highest = std::fmax(highest, g.rise);
        worstMass = std::fmax(worstMass, std::fabs(TotalMass(*s) - mass));
    }
    std::printf("random: %d strokes on 30 men, %d cut something (poke %d, not through %d, slow %d, crooked %d, joined %d, small %d, "
                "full %d); at most %d pieces\n",
                strokes, cut, refused[1], refused[2], refused[3], refused[5], refused[6], refused[7], full, most);
    std::printf("        all asleep within %.1f s; deepest %.1f cm (at rest %.1f), joints %.1f cm, fastest %.1f m/s, highest %.1f m\n",
                worstSleep, worstDeep * 100, worstRest * 100, worstGap * 100, fastest, highest);
    Check("300 strokes", strokes == 300);
    Check("most of them cut", cut > 200);
    Check("no piece went bad", frozen == 0);
    Check("every one asleep within 7 s", late == 0);
    CheckLess("nothing under the ground (m)", worstDeep, 0.05);
    CheckLess("at rest on it (m)", worstRest, 0.015);
    CheckLess("no joint torn open (m)", worstGap, 0.05);
    CheckLess("nothing flies (m/s)", fastest, 9.01);
    CheckLess("nothing goes up (m)", highest, 3.0);
    CheckLess("no weight is lost (kg)", worstMass, 0.1);
}

// --- 6. Rest, the ground, the clock ------------------------------------------------------------------------------------

void Rest() {
    const Ground flat;
    const auto r = Corpse(false, 0.02f, Vec3{});
    auto s = Take(*r);
    CutAll(s.get(), V3(0, 0, 1.15f), V3(0, 0.3f, 1), V3(0, 1, -0.3f), 8.0f);
    Rested("the waist", s.get(), flat, 6.0f);
    std::vector<Pose> was;
    std::vector<uint32_t> ids;
    for (int i = 0; i < kMostPieces; ++i) {
        if (!s->at(i).used) continue;
        ids.push_back(s->at(i).id);
        was.emplace_back();
        s->GetPose(ids.back(), &was.back());
    }
    for (int i = 0; i < 900; ++i) {
        if (i % 20 == 0) s->SetGround(flat);  // the same ground again, as the game side casts it
        s->Step(1.0f / 90.0f);
    }
    float drift = 0.0f;
    for (size_t i = 0; i < ids.size(); ++i) {
        Pose p;
        s->GetPose(ids[i], &p);
        for (int k = 0; k < kRoles; ++k) drift = std::fmax(drift, Length(p.bone[k].p - was[i].bone[k].p));
    }
    Check("asleep for ten seconds, and still", s->stats().awake == 0 && drift == 0.0f);
    const uint32_t id = ids[0];
    const Vec3 at = s->at(s->SlotOf(id)).centre;
    Check("a hand laid on it does not wake it", !s->Push(id, at, V3(0.5f, 0, 0)) && s->stats().awake == 0);
    Check("a kick does", s->Push(id, at, V3(60.0f, 0, 0)));
    s->Step(1.0f / 90.0f);
    Check("and it moves", s->stats().awake >= 1);
    CheckLess("asleep again (s)", Run(s.get(), flat, 6.0f).asleepAt, 5.0);
    // The ground taken from under him: he falls; put back: he lies.
    s->SetGround(Ground::Flat(-0.3f));
    Check("new ground under it wakes it", s->at(s->SlotOf(id)).asleep == false);
    Run(s.get(), Ground::Flat(-0.3f), 6.0f);
    Check("and it lies on that", s->stats().awake == 0 && s->at(s->SlotOf(id)).centre.z < 0.0f);
    s->SetGround(flat);
    const Watch up = Run(s.get(), flat, 6.0f);
    CheckLess("ground raised under it lifts it, never throws it (m/s)", up.fastest, 2.5);
    s->End();
    Check("let go: nothing is left", !s->begun() && !s->sliced() && s->Pieces() == 0);
    s->Step(0.01f);
    Check("it can be used again, with new ids", s->Begin(*r) && First(*s) > id);
    s->End();
}

float Stair(void*, float x, float, Vec3* n) {
    *n = V3(0, 0, 1);
    return x < 0.2f ? 0.0f : -0.17f * std::floor((x - 0.2f) / 0.3f + 1.0f);
}

void Grounds() {
    {
        const Ground slope = Ground::Sloped(Vec3{}, Unit(V3(0.36f, 0, 1)));  // 20 degrees
        const auto r = Corpse(false, 0.1f, Vec3{}, slope);
        auto s = Take(*r, slope);
        CutAll(s.get(), V3(0, 0, 1.2f), V3(0.4f, 0.2f, 1), V3(0, 1, 0), 8.0f);
        CutAll(s.get(), V3(0, 0, 0.6f), V3(0, 0.2f, 1), V3(0, 1, 0), 8.0f);
        Rested("a 20 degree slope", s.get(), slope, 7.0f);
    }
    {
        Ground stairs;
        stairs.kind = Ground::Kind::Callback;
        stairs.fn = Stair;
        const auto r = Corpse(false, 0.05f, V3(1.0f, 0, 0), stairs);
        auto s = Take(*r, stairs);
        CutAll(s.get(), V3(0, 0, 1.2f), V3(0, 0.3f, 1), V3(0, 1, 0), 8.0f);
        CutAll(s.get(), V3(0, 0, 0.7f), V3(0.2f, 0, 1), V3(1, 0, 0), 8.0f);
        const Watch w = Run(s.get(), stairs, 9.0f);
        Check("stairs: all asleep", s->stats().awake == 0);
        CheckLess("stairs: nothing flies (m/s)", w.fastest, 9.01);
        CheckLess("stairs: asleep in time (s)", w.asleepAt < 0 ? 99.0f : w.asleepAt, 8.0);
        std::printf("stairs: asleep at %.1f s, fastest %.1f m/s, farthest %.1f m\n", w.asleepAt, w.fastest, w.far);
    }
    {
        // Mushin: a tenth of the time an image, ten times the images; the same fall.
        std::vector<Vec3> end[2];
        for (int slow = 0; slow < 2; ++slow) {
            const auto r = Corpse(false, 0.02f, V3(0, 1, 0));
            auto s = Take(*r);
            s->Cut(Plane(First(*s), V3(0, 0, 1.2f), V3(0, 0.5f, 1), V3(0, 1, -0.5f)));
            const float dt = slow ? 1.0f / 900.0f : 1.0f / 90.0f;
            for (int i = 0; i < (slow ? 450 : 45); ++i) s->Step(dt);
            for (int i = 0; i < kMostPieces; ++i) {
                if (s->at(i).used && s->at(i).mass > 10.0f) end[slow].push_back(s->at(i).centre);
            }
            if (slow) {
                const Vec3 was = s->at(0).centre;
                s->Step(0.0f);
                s->Step(-1.0f);
                s->Step(std::nanf(""));
                Check("a pause moves nothing", Length(s->at(0).centre - was) == 0.0f);
                s->Step(3.0f);
                Check("a hitch is one short step", Length(s->at(0).centre - was) < 0.5f);
                Rested("Mushin", s.get(), Ground{}, 6.0f);
            }
        }
        float apart = 0.0f;
        for (size_t i = 0; i < end[0].size(); ++i) apart = std::fmax(apart, Length(end[0][i] - end[1][i]));
        CheckLess("Mushin's clock: the same fall half a second on (m)", apart, 0.08);
        std::printf("Mushin: ten images of a tenth for one: %.1f cm apart after 0.5 s\n", apart * 100);
    }
}

// --- 7. The stroke --------------------------------------------------------------------------------------------------------

std::unique_ptr<Sliced> Standing() {
    static const auto r = Corpse(false, 0.0f, Vec3{});
    return Take(*r);
}

void Strokes() {
    double clock = 1.0;
    Swing waist;
    waist.at = V3(0, 0, 1.18f);
    waist.way = V3(0, 1, 0);
    waist.blade = V3(-1, 0, 0);  // from the front
    waist.speed = 8.0f;
    {
        // A clean one, at every phase of the images and rate.
        int cut = 0, runs = 0, twice = 0;
        float off = 0.0f, tilt = 0.0f;
        for (const float fps : {45.0f, 72.0f, 90.0f, 120.0f}) {
            for (float phase = 0.0f; phase < 1.0f; phase += 0.125f) {
                for (const float speed : {3.0f, 6.0f, 10.0f, 16.0f}) {
                    auto s = Standing();
                    StrokeReader reader;
                    Swing w = waist;
                    w.speed = speed;
                    const Told t = Play(&reader, 0, w, s.get(), &clock, fps, 0, true, 0.0f, phase);
                    ++runs;
                    cut += t.cuts > 0 ? 1 : 0;
                    twice += s->Pieces() != 4 ? 1 : 0;
                    if (s->Pieces() != 4) std::printf("      %.0f fps, %.0f m/s, phase %.2f: %d pieces\n", fps, speed, phase, s->Pieces());
                    if (!t.cuts) std::printf("      %.0f fps, %.0f m/s, phase %.2f: %s, cover %.2f\n", fps, speed, phase, WhyName(t.last), t.v.cover);
                    if (!s->Records()) continue;
                    const CutRecord& c = s->record(0);
                    tilt = std::fmax(tilt, std::acos(Clamp(std::fabs(c.normal.z), 0, 1)) / kDeg);
                    off = std::fmax(off, std::fabs(Dot(c.normal, V3(0, 0, 1.18f) - c.point)));
                }
            }
        }
        Check("a clean stroke cuts, whatever the images' beat", cut == runs);
        Check("the trunk and both arms, each once", twice == 0);
        CheckLess("along the blade's plane (deg)", tilt, 2.0);
        CheckLess("where the blade went (m)", off, 0.02);
        std::printf("strokes: %d of %d clean ones at 45-120 fps and 3-16 m/s cut; the plane within %.1f deg and %.1f cm\n", cut, runs, tilt,
                    off * 100);
    }
    {
        // Every second image lost, two of three lost.
        for (const uint32_t drop : {0xAAAAAAAAu, 0xDB6DB6DBu}) {
            for (const float speed : {5.0f, 12.0f}) {
                auto s = Standing();
                StrokeReader reader;
                Swing w = waist;
                w.speed = speed;
                const Told t = Play(&reader, 0, w, s.get(), &clock, 90.0f, drop);
                Check("dropped images: still cut, each part once", t.cuts >= 1 && s->Pieces() == 4, WhyName(t.last));
                if (s->Pieces() != 4) std::printf("      %d pieces, %d cuts\n", s->Pieces(), t.cuts);
            }
        }
        // Tracking lost for a fifth of a second in the middle: what lay between was not swept.
        auto s = Standing();
        StrokeReader reader;
        reader.Feed(0, waist.At(-0.7f, clock));
        reader.Feed(0, waist.At(0.7f, clock + 0.2));
        Verdict v[4];
        Check("a lost blade that comes back beyond him has cut nothing", reader.Read(0, s.get(), v, 4) == 0);
    }
    {
        // A blade told one image late, against a man thrown at 3 m/s: the cut is that image's way off.
        float off = 0.0f;
        for (const float fps : {72.0f, 90.0f}) {
            const auto r = Corpse(false, 0.0f, V3(0, 0, 3.0f));
            auto s = Take(*r, Ground::Flat(-3.0f));
            CutOrder far = Plane(First(*s), V3(0, 0, 0.2f), V3(0, 0, 1), V3(0, 1, 0));
            s->Cut(far);  // his feet, so that the pieces' own solver has him
            const uint32_t trunk = s->at(0).id;
            StrokeReader reader;
            const float speed = 10.0f, dt = 1.0f / fps;
            BladeImage last = waist.At(-0.8f, clock);
            float at = 0.0f;
            bool cut = false;
            for (float d = -0.8f; d < 0.8f && !cut; d += speed * dt) {
                s->Step(dt);
                clock += dt;
                BladeImage b = last;
                b.t = clock;
                last = waist.At(d, clock);
                reader.Feed(0, b);
                Verdict v[8];
                const int n = reader.Read(0, s.get(), v, 8);
                for (int k = 0; k < n; ++k) cut = cut || v[k].why == Why::Cut;
                if (cut) at = s->record(s->Records() - 1).point.z;
            }
            Check("a blade one image late still cuts a flying man", cut);
            Check("and it is he that is cut, whole till then", s->SlotOf(trunk) < 0);
            off = std::fmax(off, std::fabs(at - 1.18f));
        }
        CheckLess("and the plane is within what he moved meanwhile (m)", off, 0.09);
        std::printf("strokes: one image late against a man flying at 3 m/s: the plane %.1f cm off\n", off * 100);
    }
    {
        // Jitter: a cut once, then the blade shaking in the cut; and a shaking blade resting in him.
        auto s = Standing();
        StrokeReader reader;
        Swing w = waist;
        const Told t = Play(&reader, 0, w, s.get(), &clock, 90.0f, 0, true, 0.004f);
        Check("a shaking hand still cuts each part once", t.cuts >= 1 && s->Pieces() == 4);
        const int pieces = s->Pieces();
        Swing hold = waist;
        hold.at = V3(0, 0, 1.18f);
        hold.speed = 0.05f;
        hold.reach = 0.02f;
        const Told h = Play(&reader, 0, hold, s.get(), &clock, 90.0f, 0, false, 0.006f);
        Check("a shaking blade held in the cut cuts nothing", h.cuts == 0 && s->Pieces() == pieces);
        // Through and at once back again: a second stroke, along the first: no crumbs.
        auto b = Standing();
        StrokeReader two;
        Play(&two, 0, waist, b.get(), &clock);
        const int after = b->Pieces();
        Swing back = waist;
        back.way = V3(0, -1, 0);
        const Told k = Play(&two, 0, back, b.get(), &clock);
        Check("back along the same cut: nothing", k.cuts == 0 && b->Pieces() == after, WhyName(k.last));
        back.at.z = 1.42f;
        back.way = V3(0, 1, 0);
        const Told u = Play(&two, 0, back, b.get(), &clock);
        Check("higher up: a second cut", u.cuts >= 1);
    }
    {
        // Pokes: along the blade, straight and with a wavering hand; in and out.
        int cuts = 0, told = 0;
        for (const float slant : {0.0f, 0.1f, 0.2f}) {
            for (const float speed : {3.0f, 8.0f}) {
                auto s = Standing();
                StrokeReader reader;
                for (int leg = 0; leg < 2; ++leg) {
                    for (float d = 0.0f; d < 0.7f; d += speed / 90.0f) {
                        const float in = leg ? 0.7f - d : d;
                        BladeImage b;
                        b.tip = V3(0.5f - in, slant * in, 1.2f);
                        b.hilt = b.tip + V3(0.75f, 0, 0);
                        b.t = clock += 1.0 / 90.0;
                        b.ok = true;
                        reader.Feed(0, b);
                        Verdict v[8];
                        const int n = reader.Read(0, s.get(), v, 8);
                        for (int k = 0; k < n; ++k) cuts += v[k].why == Why::Cut ? 1 : 0, ++told;
                    }
                }
            }
        }
        Check("a poke never cuts", cuts == 0);
        Check("but is told, for the corpse hit", told > 0);
    }
    {
        // Scrapes: the tip's last few centimetres across him.
        int cuts = 0, runs = 0;
        for (const float deep : {0.01f, 0.03f, 0.05f}) {
            for (const float speed : {4.0f, 8.0f, 14.0f}) {
                auto s = Standing();
                StrokeReader reader;
                Swing w = waist;
                w.arc = 0.0f;
                w.on = 1.0f;
                w.at = V3(0.12f - deep, 0, 1.2f);
                cuts += Play(&reader, 0, w, s.get(), &clock).cuts;
                ++runs;
            }
        }
        Check("a scrape never cuts", cuts == 0);
        // Slow: pressed through.
        auto s = Standing();
        StrokeReader reader;
        Swing slow = waist;
        slow.speed = 1.2f;
        Check("a slow press does not cut", Play(&reader, 0, slow, s.get(), &clock).cuts == 0);
        // The flat of the blade.
        Swing flat = waist;
        flat.edge = V3(0, 0, 1);
        const Told f = Play(&reader, 0, flat, s.get(), &clock);
        Check("the flat of the blade does not cut", f.cuts == 0 && f.last == Why::Flat, WhyName(f.last));
        flat.edge = Unit(V3(0, 1, 0.5f));
        Check("a little off the edge does", Play(&reader, 0, flat, s.get(), &clock).cuts >= 1);
    }
    {
        // Stopped half way in, then pulled back out.
        auto s = Standing();
        StrokeReader reader;
        int cuts = 0, inside = 0;
        for (int leg = 0; leg < 2; ++leg) {
            for (float d = -0.5f; d < 0.0f; d += 8.0f / 90.0f) {
                reader.Feed(0, waist.At(leg ? -0.5f - d : d, clock += 1.0 / 90.0));
                Verdict v[8];
                const int n = reader.Read(0, s.get(), v, 8);
                for (int k = 0; k < n; ++k) cuts += v[k].why == Why::Cut, inside += v[k].why == Why::Shallow;
            }
        }
        (void)cuts;  // the arm on this side is through
        Check("stopped inside and pulled back: the trunk is whole, and it is told", Same(*s, kPelvis, kChest) && inside >= 1);
    }
    {
        // Past the arm only, close to the trunk: the arm.
        auto s = Standing();
        StrokeReader reader;
        Swing w;
        w.at = V3(0, 0.21f, 1.30f);
        w.way = V3(1, 0, 0);
        w.blade = V3(0, -1, 0);
        w.on = 0.95f;
        w.arc = 0.0f;
        const Told t = Play(&reader, 0, w, s.get(), &clock);
        Check("the tip through the arm takes only the arm", t.cuts == 1 && t.v.result.cutRoles == 1u << kUpperArmL, WhyName(t.last));
        // The whole blade: arm, trunk and arm in one stroke.
        w.on = 0.5f;
        w.at = V3(0, 0, 1.30f);
        auto b = Standing();
        const Told all = Play(&reader, 0, w, b.get(), &clock);
        Check("one stroke through arms and trunk", all.cuts == 1 && b->Pieces() == 4, WhyName(all.last));
        std::printf("strokes: the tip alone takes the arm; the whole blade there makes %d pieces\n", b->Pieces());
    }
    {
        // Two blades at once, crossing.
        auto s = Standing();
        StrokeReader reader;
        Swing a, b;
        a.at = b.at = V3(0, 0, 1.25f);
        a.way = Unit(V3(0, 1, -1));
        b.way = Unit(V3(0, -1, -1));
        a.blade = b.blade = V3(-1, 0, 0);
        int cuts = 0;
        for (float d = -0.8f; d <= 0.8f; d += 8.0f / 90.0f) {
            clock += 1.0 / 90.0;
            s->Step(1.0f / 90.0f);
            reader.Feed(0, a.At(d, clock));
            reader.Feed(1, b.At(d, clock));
            Verdict v[16];
            int n = reader.Read(0, s.get(), v, 16);
            for (int k = 0; k < n; ++k) cuts += v[k].why == Why::Cut;
            n = reader.Read(1, s.get(), v, 16);
            for (int k = 0; k < n; ++k) cuts += v[k].why == Why::Cut;
        }
        Check("two crossing blades: an X", cuts >= 3 && s->Pieces() >= 4);
        std::printf("two blades crossing: %d cuts, %d pieces\n", cuts, s->Pieces());
        Rested("two blades crossing", s.get(), Ground{}, 7.0f);
    }
    {
        // The killing stroke: the blade is half through, or already out, when he becomes a body.
        for (const float dead : {-0.1f, 0.0f, 0.15f, 0.45f}) {
            StrokeReader reader;
            auto s = std::make_unique<Sliced>();
            int cuts = 0;
            for (float d = -0.8f; d <= 0.8f; d += 8.0f / 90.0f) {
                reader.Feed(0, waist.At(d, clock += 1.0 / 90.0));
                Verdict v[8];
                int n = 0;
                if (!s->begun() && d >= dead) {
                    s = Standing();
                    n = reader.ReadKill(0, s.get(), v, 8);
                } else if (s->begun()) {
                    n = reader.Read(0, s.get(), v, 8);
                }
                for (int k = 0; k < n; ++k) cuts += v[k].why == Why::Cut;
            }
            Check("the killing stroke is the first cut", cuts >= 1 && s->Pieces() == 4 && !Same(*s, kPelvis, kChest));
        }
    }
    {
        // Bad images.
        auto s = Standing();
        StrokeReader reader;
        BladeImage b = waist.At(0, clock);
        b.tip.x = std::nanf("");
        reader.Feed(0, b);
        reader.Feed(5, waist.At(0, clock));
        Verdict v[4];
        Check("bad images are nothing", reader.Read(0, s.get(), v, 4) == 0 && reader.Read(5, s.get(), v, 4) == 0);
    }
}

// --- 8. Budget and time --------------------------------------------------------------------------------------------------------

void Budget() {
    BodyView v[5];
    for (int i = 0; i < 5; ++i) {
        v[i].used = true;
        v[i].pieces = 14;
        v[i].since = 60.0 - 10.0 * i;
        v[i].sinceCut = 20.0;
    }
    bool refuse = false;
    Check("room for more: nobody goes", LetGo(v, 5, 4, 100, &refuse) == -1 && !refuse);
    Check("full: the oldest goes", LetGo(v, 5, 4, 70, &refuse) == 0 && !refuse);
    v[0].awakeRigids = 3;
    Check("not one that moves", LetGo(v, 5, 4, 70, &refuse) == 1);
    v[1].sinceCut = 1.0;
    Check("nor one just cut", LetGo(v, 5, 4, 70, &refuse) == 2);
    Check("nor the one being cut", LetGo(v, 5, 2, 70, &refuse) == 3);
    for (BodyView& b : v) b.awakeRigids = 1;
    Check("nobody can go: the cut is refused, not the frame", LetGo(v, 5, 4, 70, &refuse) == -1 && refuse);
    // One man's limit.
    Tuning few;
    few.most = 5;
    const auto r = Corpse(false, 0.0f, Vec3{});
    auto s = Take(*r, Ground{}, few);
    int why[10] = {};
    for (int i = 0; i < 6; ++i) CutAll(s.get(), V3(0, 0, 1.55f - 0.2f * i), V3(0, 0, 1), V3(0, 1, 0), 8.0f, why);
    Check("one man's limit holds", s->Pieces() <= 5 && why[static_cast<int>(Why::Full)] > 0);
    for (const TuningRow& row : kTuningRows) {
        const Tuning d;
        Check("a default within its bounds", d.*row.value >= row.least && d.*row.value <= row.most, row.name);
    }
}

double Now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

void Time() {
    std::vector<std::unique_ptr<Sliced>> men;
    double cutTime = 0.0, worstCut = 0.0;
    int cuts = 0;
    for (int i = 0; i < 5; ++i) {
        const auto r = Corpse(i % 2 == 0, 0.05f, V3(0.3f * i - 0.6f, 0.5f, 0.5f));
        men.push_back(Take(*r));
        Random rnd{static_cast<uint32_t>(31 + i)};
        for (int k = 0; k < 40 && men.back()->Pieces() < 8; ++k) {
            const Vec3 n = Unit(V3(rnd(-0.5f, 0.5f), rnd(-0.5f, 0.5f), 1));
            const uint32_t id = men.back()->at(0).id;
            const double t = Now();
            const CutResult c = men.back()->Cut(Plane(id, men.back()->at(0).centre + V3(0, 0, rnd(-0.4f, 0.4f)), n, Perpendicular(n)));
            const double d = Now() - t;
            if (c.why == Why::Cut) {
                cutTime += d;
                worstCut = std::fmax(worstCut, d);
                ++cuts;
            }
        }
    }
    int pieces = 0, rigids = 0;
    for (const auto& m : men) pieces += m->Pieces(), rigids += m->stats().rigids;
    double awakeSum = 0.0, asleep = 0.0;
    std::vector<double> first;
    for (int f = 0; f < 90 * 8; ++f) {
        int awake = 0;
        for (const auto& m : men) awake += m->stats().awakeRigids;
        const float share = RateFor(awake);
        const double t = Now();
        for (const auto& m : men) m->Step(1.0f / 90.0f, share);
        const double d = Now() - t;
        if (f < 90) {
            first.push_back(d);
            awakeSum += awake;
        }
        if (f >= 90 * 8 - 45) asleep += d / 45.0;
    }
    int awake = 0;
    for (const auto& m : men) awake += m->stats().awake;
    std::sort(first.begin(), first.end());  // the middle one: another program has the machine too
    const double all = first[first.size() / 2], worst = first[first.size() * 9 / 10];
    std::printf("time: 5 men, %d pieces (%d solids): %.0f us an image in the first second (%.0f awake solids; the slowest tenth %.0f us), %.1f us asleep; "
                "a cut %.0f us (the most %.0f)\n",
                pieces, rigids, all * 1e6, awakeSum / first.size(), worst * 1e6, asleep * 1e6, cutTime / cuts * 1e6, worstCut * 1e6);
    Check("5 men x 8 pieces", pieces >= 38);
    Check("all asleep", awake == 0);
    // Loose: the machine may be busy. The number printed is what counts.
    CheckLess("time an image, all awake (ms)", all * 1e3, 4.0);
    // The strokes: a blade over all five, every image.
    StrokeReader reader;
    double clock = 1.0, read = 0.0, worstRead = 0.0;
    int images = 0;
    Swing w;
    w.at = V3(0, 0, 0.5f);
    w.way = V3(1, 0, 0);
    w.blade = V3(0, 1, -0.2f);
    w.speed = 2.0f;  // too slow to cut: only the looking is timed
    for (int turn = 0; turn < 20; ++turn) {
        for (float d = -0.8f; d < 0.8f; d += w.speed / 90.0f) {
            reader.Feed(0, w.At(d, clock += 1.0 / 90.0));
            Verdict v[8];
            const double t = Now();
            for (const auto& m : men) reader.Read(0, m.get(), v, 8);
            const double e = Now() - t;
            read += e;
            worstRead = std::fmax(worstRead, e);
            ++images;
        }
        reader.Feed(0, Nothing());
    }
    std::printf("time: reading one blade against all of them %.1f us an image (the most %.0f); one man takes %.0f KB\n", read / images * 1e6,
                worstRead * 1e6, sizeof(Sliced) / 1024.0);
}

// --- The pictures -----------------------------------------------------------------------------------------------------------------

Vec3 g_middle;  // the picture's
void Frame(FILE* f, const char* name, float t, const Sliced& s) {
    for (int i = 0; i < kMostCells; ++i) {
        const Sliced::Cell& c = s.cell(i);
        if (!c.used) continue;
        const Sliced::Rigid& r = s.rigid(c.rigid);
        for (int k = 0; k < c.hull.faces; ++k) {
            std::fprintf(f, "%s;%.3f;%u;%d;%d", name, t, s.at(c.piece).id, static_cast<int>((c.hull.cut >> k) & 1ull), s.at(c.piece).asleep ? 1 : 0);
            for (int e = c.hull.first[k]; e < c.hull.first[k + 1]; ++e) {
                const Vec3 p = r.x + Rotate(r.q, c.hull.v[c.hull.index[e]]) - g_middle;
                std::fprintf(f, ";%.4f,%.4f,%.4f", p.x, p.y, p.z);
            }
            std::fprintf(f, "\n");
        }
    }
}
int Dump(const char* path) {
    FILE* f = nullptr;
#ifdef _MSC_VER
    if (fopen_s(&f, path, "w")) f = nullptr;
#else
    f = std::fopen(path, "w");
#endif
    if (!f) return 1;
    static const float kAt[] = {0.0f, 0.1f, 0.2f, 0.35f, 0.5f, 0.7f, 1.0f, 3.0f};
    const auto play = [&](const char* name, std::unique_ptr<Sliced> s, auto&& each) {
        int next = 0;
        for (int i = 0; next < 8; ++i) {
            const float t = i / 90.0f;
            each(s.get(), i);
            if (t + 1e-4f >= kAt[next]) Frame(f, name, kAt[next++], *s);
            s->Step(1.0f / 90.0f);
        }
    };
    const auto stand = [](bool fight) { return Take(*Corpse(fight, 0.0f, Vec3{})); };
    play("The waist", stand(false), [](Sliced* s, int i) {
        if (i == 0) CutAll(s, V3(0, 0, 1.15f), V3(0, 0.1f, 1), V3(0, 1, -0.1f), 8.0f);
    });
    play("Shoulder to hip", stand(true), [](Sliced* s, int i) {
        if (i == 0) CutAll(s, V3(0, 0, 1.18f), V3(0, 0.75f, 0.66f), V3(0, 0.66f, -0.75f), 9.0f);
    });
    play("Head to groin", stand(false), [](Sliced* s, int i) {
        if (i == 0) CutAll(s, V3(0, 0, 1.2f), V3(0, 1, 0.02f), V3(0, 0, -1), 9.0f);
    });
    play("Both thighs", stand(true), [](Sliced* s, int i) {
        if (i == 0) CutAll(s, V3(0, 0, 0.66f), V3(0, -0.1f, 1), V3(0, 1, 0.1f), 8.0f);
    });
    play("Bamboo: a cut every 0.1 s", stand(false), [](Sliced* s, int i) {
        if (i % 9 || i >= 72) return;
        float lo, hi;
        Extent(*s, V3(0, 0, 1), &lo, &hi);
        const float z = lo + (hi - lo) * (0.90f - 0.1f * (i / 9));
        CutAll(s, V3(0, 0, z), Unit(V3(0, i % 2 ? 0.25f : -0.25f, 1)), V3(0, i % 2 ? 1.0f : -1.0f, 0), 8.0f);
    });
    {
        auto s = Take(*Corpse(false, 4.0f, V3(0, -1.2f, 0)));
        g_middle = V3(s->at(0).centre.x, s->at(0).centre.y, 0);
        play("Lying: a cut every 0.1 s", std::move(s), [](Sliced* b, int i) {
            if (i % 9 || i >= 72) return;
            float lo, hi;
            Extent(*b, V3(0, 1, 0), &lo, &hi);
            CutAll(b, V3(0, lo + (hi - lo) * (0.12f + 0.11f * (i / 9)), 0.1f), V3(0.1f, 1, 0), V3(0, 0, -1), 8.0f);
        });
    }
    std::fclose(f);
    return 0;
}

}  // namespace

// A cut while his mesh is still being made: the ragdoll goes on having him (Carry), then the pieces part.
void TestCarry() {
    for (int round = 0; round < 6; ++round) {
        auto r = Corpse(round % 2 == 1, 0.1f + 0.15f * static_cast<float>(round), V3(1.5f, 0.4f, 0.5f));
        auto s = Take(*r);
        r->Step(1.0f / 90.0f);
        s->Carry(*r);  // whole: as Follow
        const Vec3 hips = r->body(kBAbdomen).x;
        Check("carry: cut", CutAll(s.get(), hips, Unit(V3(0.2f, 0.1f, 1)), V3(0, 1, 0), 8.0f) >= 1);
        CutAll(s.get(), r->body(kBThighL).x, Unit(V3(0.1f, 0.4f, 1)), V3(0, 1, 0), 8.0f);
        std::vector<uint32_t> ids;
        for (int i = 0; i < kMostPieces; ++i) {
            if (s->at(i).used) ids.push_back(s->at(i).id);
        }
        float worst = 0.0f, turned = 0.0f;
        for (int k = 0; k < 12; ++k) {
            r->Step(1.0f / 90.0f);
            s->Carry(*r);
            Pose rag, own;
            r->GetPose(&rag);
            for (const uint32_t id : ids) {
                s->GetPose(id, &own);
                for (int b = 0; b < kRoles; ++b) {
                    worst = std::fmax(worst, Length(own.bone[b].p - rag.bone[b].p));
                    turned = std::fmax(turned, Length(Rotate(own.bone[b].q, V3(1, 0, 0)) - Rotate(rag.bone[b].q, V3(1, 0, 0))));
                }
            }
        }
        CheckLess("carry: every piece is where the ragdoll has him", worst, 1e-3);
        CheckLess("carry: and turned as it is", turned, 1e-2);
        Pose rag, own;
        r->GetPose(&rag);
        s->Step(1.0f / 90.0f);
        float jump = 0.0f;
        for (const uint32_t id : ids) {
            s->GetPose(id, &own);
            const uint32_t mine = s->OwnRoles(id);
            for (int b = 0; b < kRoles; ++b) {
                if ((mine >> b) & 1u) jump = std::fmax(jump, Length(own.bone[b].p - rag.bone[b].p));
            }
        }
        CheckLess("carry: they part from there with no jump", jump, 0.12);
        for (int k = 0; k < 450; ++k) s->Step(1.0f / 90.0f);
        Check("carry: and lie on the ground", s->sliced() && s->stats().deepest < 0.03f);
    }
}

int main(int argc, char** argv) {
    if (argc == 3 && std::strcmp(argv[1], "dump") == 0) return Dump(argv[2]);
    const double t = Now();
    Solids();
    Cuts();
    Free();
    Thrown();
    Bamboo();
    RandomStrokes();
    Rest();
    Grounds();
    Strokes();
    TestCarry();
    Budget();
    Time();
    std::printf("%d checks, %d failed (%.1f s)\n", g_checks, g_failures, Now() - t);
    return g_failures ? 1 : 0;
}
