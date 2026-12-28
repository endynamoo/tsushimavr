// Offline checks for the whole-body slicing's geometry (src/game/MeshCut.h, docs/MESH-CUT.md) on made-up meshes
// only: solids cut by planes, a jointed man in armour, cloth and hair cut in 200 random poses, twelve strokes in a
// row, planes through vertices, along edges and in faces, garbage refused, the cost at 60,000 triangles.
//   build\bin\mesh_cut_selftest.exe [--picture <out.bmp>]
//       the made-up man cut and pushed apart (docs/mesh-slicing/)
//   build\bin\mesh_cut_selftest.exe --install <game dir> [--dump <prefix>] [--look <n>] [--core 0]
//       the samurai's own meshes read from an install (read only) and cut ten times: what each cut line did; pictures
//       to <prefix>_*.bmp (a scratch folder: nothing of the game goes into the repository)

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <intrin.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <limits>
#include <map>
#include <string>
#include <vector>

#include "game/MeshCut.h"
#include "mesh_cut_picture.h"

namespace mc = tsv::meshcut;
using mc::Dot;
using mc::Len;
using mc::M34;
using mc::V3;

int g_checks = 0;
int g_failures = 0;
bool g_talk = false;  // --talk 1: every cut line and piece of the dressed man
bool g_core = true;   // --core 0: --install without Options::core

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        if (g_failures < 60) std::printf("FAIL %s\n", name);
    }
}

namespace {

double Ms(std::chrono::steady_clock::time_point t) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
}

// This thread's own time on a core, in ms at the processor's rated speed: what the work costs whatever else runs.
double OwnMs() {
    static const double perMs = [] {
        const auto t = std::chrono::steady_clock::now();
        const unsigned long long c = __rdtsc();
        while (Ms(t) < 20.0) {
        }
        return static_cast<double>(__rdtsc() - c) / Ms(t);
    }();
    unsigned long long c = 0;
    QueryThreadCycleTime(GetCurrentThread(), &c);
    return static_cast<double>(c) / perMs;
}

// The same numbers on every machine.
struct Rng {
    uint64_t s = 0x1234567ULL;
    explicit Rng(uint64_t seed) : s(seed * 0x9E3779B97F4A7C15ULL + 1) {}
    uint32_t Next() {
        s ^= s >> 12;
        s ^= s << 25;
        s ^= s >> 27;
        return static_cast<uint32_t>((s * 0x2545F4914F6CDD1DULL) >> 32);
    }
    float F(float a, float b) { return a + (b - a) * static_cast<float>(Next() / 4294967296.0); }
    V3 Dir() {
        for (;;) {
            const V3 v{F(-1, 1), F(-1, 1), F(-1, 1)};
            const float l = Len(v);
            if (l > 0.1f && l < 1.0f) return v * (1.0f / l);
        }
    }
};

// --- Made-up meshes --------------------------------------------------------------------------------------------

struct Made {
    std::vector<V3> p;
    std::vector<uint16_t> j;  // 4 a vertex
    std::vector<float> w;     // 4 a vertex
    std::vector<float> a;     // normal 3, uv 2, tangent sign 1
    std::vector<uint32_t> index;
    std::vector<mc::SubmeshView> subs;
    static constexpr int kFloats = 6;

    uint32_t Add(V3 q, V3 n = {0, 0, 1}, float u = 0.0f, float v = 0.0f, uint16_t joint = 0) {
        p.push_back(q);
        j.insert(j.end(), {joint, 0, 0, 0});
        w.insert(w.end(), {1.0f, 0.0f, 0.0f, 0.0f});
        a.insert(a.end(), {n.x, n.y, n.z, u, v, 1.0f});
        return static_cast<uint32_t>(p.size() - 1);
    }
    void Tri(uint32_t x, uint32_t y, uint32_t z) { index.insert(index.end(), {x, y, z}); }
    void Sub(uint32_t material) {
        const uint32_t from = subs.empty() ? 0 : subs.back().firstIndex + subs.back().indexCount;
        subs.push_back({from, static_cast<uint32_t>(index.size()) - from, material});
    }
};

constexpr mc::Lane kLanes[3] = {{3, mc::Rule::Direction}, {2, mc::Rule::Lerp}, {1, mc::Rule::Nearest}};

mc::MeshView View(const Made& m) {
    mc::MeshView v;
    v.positions = m.p.data();
    v.vertexCount = static_cast<uint32_t>(m.p.size());
    v.joints = m.j.data();
    v.weights = m.w.data();
    v.attributes = m.a.data();
    v.attributeStride = Made::kFloats * 4;
    v.lanes = kLanes;
    v.laneCount = 3;
    v.indices = m.index.data();
    v.indexBytes = 4;
    v.indexCount = static_cast<uint32_t>(m.index.size());
    v.submeshes = m.subs.data();
    v.submeshCount = static_cast<int>(m.subs.size());
    return v;
}

// A grid of nu x nv cells bent by `at`; closed along u or v when wrapped (its seam's vertices doubled, as a
// texture's seam is).
void Grid(Made* m, int nu, int nv, const std::function<V3(float, float)>& at, bool flip = false) {
    const uint32_t base = static_cast<uint32_t>(m->p.size());
    for (int v = 0; v <= nv; ++v) {
        for (int u = 0; u <= nu; ++u) {
            const float fu = static_cast<float>(u) / nu, fv = static_cast<float>(v) / nv;
            const V3 q = at(fu, fv), du = at(fu + 1e-3f, fv) - at(fu - 1e-3f, fv), dv = at(fu, fv + 1e-3f) - at(fu, fv - 1e-3f);
            V3 n = Cross(du, dv);
            const float l = Len(n);
            n = l > 1e-12f ? n * ((flip ? -1.0f : 1.0f) / l) : V3{0, 0, 1};
            m->Add(q, n, fu, fv);
        }
    }
    for (int v = 0; v < nv; ++v) {
        for (int u = 0; u < nu; ++u) {
            const uint32_t a = base + v * (nu + 1) + u, b = a + 1, c = a + nu + 1, d = c + 1;
            if (flip) {
                m->Tri(a, d, b);
                m->Tri(a, c, d);
            } else {
                m->Tri(a, b, d);
                m->Tri(a, d, c);
            }
        }
    }
}

constexpr float kPi = 3.14159265f;

float Snap(float v) { return std::round(v * 65536.0f) / 65536.0f; }
V3 Snap(V3 v) { return {Snap(v.x), Snap(v.y), Snap(v.z)}; }

Made Sphere(V3 c, float r, int n) {
    Made m;
    Grid(&m, 2 * n, n, [=](float u, float v) {
        const float a = 2 * kPi * u, b = kPi * (v - 0.5f);
        return Snap(c + V3{std::cos(a) * std::cos(b), std::sin(a) * std::cos(b), std::sin(b)} * r);
    });
    m.Sub(1);
    return m;
}

Made Torus(float R, float r, int n) {
    Made m;
    Grid(&m, 2 * n, n, [=](float u, float v) {
        const float a = 2 * kPi * u, b = 2 * kPi * v;
        return Snap(V3{std::cos(a) * (R + r * std::cos(b)), std::sin(a) * (R + r * std::cos(b)), r * std::sin(b)});
    });
    m.Sub(1);
    return m;
}

void Tube(Made* m, V3 c, float rx, float ry, float z0, float z1, int nu, int nv, bool inward, float share = 1.0f) {
    Grid(m, nu, nv, [=](float u, float v) {
        const float a = 2 * kPi * u * share;
        return Snap(c + V3{std::cos(a) * rx, std::sin(a) * ry, z0 + (z1 - z0) * v});
    }, inward);
}

Made Box(V3 h) {
    Made m;
    const int f[6][4] = {{0, 2, 3, 1}, {4, 5, 7, 6}, {0, 1, 5, 4}, {2, 6, 7, 3}, {0, 4, 6, 2}, {1, 3, 7, 5}};
    for (const auto& q : f) {
        uint32_t v[4];
        for (int k = 0; k < 4; ++k) {
            v[k] = m.Add({q[k] & 1 ? h.x : -h.x, q[k] & 2 ? h.y : -h.y, q[k] & 4 ? h.z : -h.z});
        }
        m.Tri(v[0], v[1], v[2]);
        m.Tri(v[0], v[2], v[3]);
    }
    m.Sub(1);
    return m;
}

// --- The made-up man ---------------------------------------------------------------------------------------------

struct Bone {
    int parent;
    V3 from, to;
    float r0, r1;
};
// Arms out, as a rest pose is. z up, facing -y.
const Bone kBones[] = {
    {-1, {0, 0, 0.95f}, {0, 0, 1.12f}, 0.135f, 0.125f},                       // 0 pelvis
    {0, {0, 0, 1.12f}, {0, 0, 1.40f}, 0.130f, 0.145f},                        // 1 chest
    {1, {0, 0, 1.42f}, {0, 0, 1.53f}, 0.060f, 0.055f},                        // 2 neck
    {2, {0, -0.01f, 1.62f}, {0, -0.01f, 1.70f}, 0.085f, 0.090f},              // 3 head
    {1, {0.17f, 0, 1.41f}, {0.44f, 0, 1.41f}, 0.060f, 0.047f},                // 4 left upper arm
    {4, {0.44f, 0, 1.41f}, {0.70f, 0, 1.41f}, 0.045f, 0.032f},                // 5 left forearm
    {5, {0.72f, 0, 1.41f}, {0.80f, 0, 1.41f}, 0.032f, 0.026f},                // 6 left hand
    {1, {-0.17f, 0, 1.41f}, {-0.44f, 0, 1.41f}, 0.060f, 0.047f},              // 7 right upper arm
    {7, {-0.44f, 0, 1.41f}, {-0.70f, 0, 1.41f}, 0.045f, 0.032f},              // 8
    {8, {-0.72f, 0, 1.41f}, {-0.80f, 0, 1.41f}, 0.032f, 0.026f},              // 9
    {0, {0.105f, 0, 0.92f}, {0.12f, 0, 0.50f}, 0.085f, 0.060f},               // 10 left thigh
    {10, {0.12f, 0, 0.50f}, {0.13f, 0, 0.10f}, 0.056f, 0.040f},               // 11 left shin
    {11, {0.13f, -0.02f, 0.05f}, {0.13f, -0.17f, 0.04f}, 0.042f, 0.032f},     // 12 left foot
    {0, {-0.105f, 0, 0.92f}, {-0.12f, 0, 0.50f}, 0.085f, 0.060f},             // 13 right thigh
    {13, {-0.12f, 0, 0.50f}, {-0.13f, 0, 0.10f}, 0.056f, 0.040f},             // 14
    {14, {-0.13f, -0.02f, 0.05f}, {-0.13f, -0.17f, 0.04f}, 0.042f, 0.032f},   // 15
};
constexpr int kBoneCount = 16;

float BoneDistance(int b, V3 p) {
    const Bone& B = kBones[b];
    const V3 d = B.to - B.from;
    const float t = std::clamp(Dot(p - B.from, d) / Dot(d, d), 0.0f, 1.0f);
    return Len(p - (B.from + d * t)) - (B.r0 + (B.r1 - B.r0) * t);
}

float ManField(V3 p) {
    float s = 0.0f;
    for (int b = 0; b < kBoneCount; ++b) s += std::exp(-BoneDistance(b, p) * 45.0f);
    return -std::log(s) / 45.0f;
}

void Skin(Made* m, uint32_t v) {  // the four nearest bones, softly
    float w[kBoneCount];
    for (int b = 0; b < kBoneCount; ++b) w[b] = std::exp(-std::max(-0.02f, BoneDistance(b, m->p[v])) * 60.0f);
    float sum = 0.0f;
    for (int k = 0; k < 4; ++k) {
        int best = 0;
        for (int b = 1; b < kBoneCount; ++b) best = w[b] > w[best] ? b : best;
        m->j[4 * v + k] = static_cast<uint16_t>(best);
        m->w[4 * v + k] = w[best] < 0.004f && k ? 0.0f : w[best];
        sum += m->w[4 * v + k];
        w[best] = -1.0f;
    }
    for (int k = 0; k < 4; ++k) m->w[4 * v + k] /= sum;
}

// One closed skin: the level surface of the bones' smooth union, by tetrahedra (six a cube, so it has no holes and
// no doubtful cases; and slivers in plenty, which is what we want).
Made ManSkin(float cell) {
    Made m;
    const V3 lo{-0.90f, -0.28f, -0.06f}, hi{0.90f, 0.20f, 1.86f};
    const int nx = static_cast<int>((hi.x - lo.x) / cell) + 1, ny = static_cast<int>((hi.y - lo.y) / cell) + 1,
              nz = static_cast<int>((hi.z - lo.z) / cell) + 1;
    std::vector<float> f(static_cast<size_t>(nx + 1) * (ny + 1) * (nz + 1));
    const auto id = [&](int x, int y, int z) { return (static_cast<size_t>(z) * (ny + 1) + y) * (nx + 1) + x; };
    const auto at = [&](size_t i) {
        const int x = static_cast<int>(i % (nx + 1)), y = static_cast<int>(i / (nx + 1) % (ny + 1)), z = static_cast<int>(i / (nx + 1) / (ny + 1));
        return lo + V3{x * cell, y * cell, z * cell};
    };
    for (size_t i = 0; i < f.size(); ++i) f[i] = ManField(at(i));
    std::map<uint64_t, uint32_t> edge;
    const auto on = [&](size_t a, size_t b) {
        if (a > b) std::swap(a, b);
        auto it = edge.find((static_cast<uint64_t>(a) << 32) | b);
        if (it != edge.end()) return it->second;
        const float t = std::clamp(f[a] / (f[a] - f[b]), 0.02f, 0.98f);
        const V3 p = at(a) * (1.0f - t) + at(b) * t;
        const float e = 0.002f;
        V3 n{ManField(p + V3{e, 0, 0}) - ManField(p - V3{e, 0, 0}), ManField(p + V3{0, e, 0}) - ManField(p - V3{0, e, 0}),
             ManField(p + V3{0, 0, e}) - ManField(p - V3{0, 0, e})};
        n = n * (1.0f / std::max(1e-9f, Len(n)));
        const uint32_t v = m.Add(p, n, p.x, p.z);
        Skin(&m, v);
        edge[(static_cast<uint64_t>(a) << 32) | b] = v;
        return v;
    };
    static const int kTets[6][4] = {{0, 5, 1, 6}, {0, 1, 2, 6}, {0, 2, 3, 6}, {0, 3, 7, 6}, {0, 7, 4, 6}, {0, 4, 5, 6}};
    for (int z = 0; z < nz; ++z) {
        for (int y = 0; y < ny; ++y) {
            for (int x = 0; x < nx; ++x) {
                const size_t c[8] = {id(x, y, z),         id(x + 1, y, z),         id(x + 1, y + 1, z),         id(x, y + 1, z),
                                     id(x, y, z + 1),     id(x + 1, y, z + 1),     id(x + 1, y + 1, z + 1),     id(x, y + 1, z + 1)};
                for (const auto& t : kTets) {
                    size_t in[4], out[4];
                    int ni = 0, no = 0;
                    for (int k : t) (f[c[k]] < 0.0f ? in[ni++] : out[no++]) = c[k];
                    if (!ni || !no) continue;
                    uint32_t v[4];
                    int n = 0;
                    if (ni == 1) {
                        for (int k = 0; k < 3; ++k) v[n++] = on(in[0], out[k]);
                    } else if (ni == 3) {
                        for (int k = 0; k < 3; ++k) v[n++] = on(in[k], out[0]);
                    } else {
                        v[0] = on(in[0], out[0]);
                        v[1] = on(in[0], out[1]);
                        v[2] = on(in[1], out[1]);
                        v[3] = on(in[1], out[0]);
                        n = 4;
                    }
                    V3 mi{}, mo{};
                    for (int k = 0; k < ni; ++k) mi = mi + at(in[k]) * (1.0f / ni);
                    for (int k = 0; k < no; ++k) mo = mo + at(out[k]) * (1.0f / no);
                    const bool right = Dot(Cross(m.p[v[1]] - m.p[v[0]], m.p[v[2]] - m.p[v[0]]), mo - mi) > 0.0f;
                    for (int k = 2; k < n; ++k) {
                        if (right) m.Tri(v[0], v[k - 1], v[k]);
                        else m.Tri(v[0], v[k], v[k - 1]);
                    }
                }
            }
        }
    }
    m.Sub(1);
    return m;
}

// What he wears: open shells, one-sided, as a game's are. Materials: 10 breastplate, 11 lined sleeve, 12 skirt,
// 13 shin guard, 14 collar, 20 hair.
Made ManArmour() {
    Made m;
    const auto skin = [&](size_t from) {
        for (uint32_t v = static_cast<uint32_t>(from); v < m.p.size(); ++v) Skin(&m, v);
    };
    Tube(&m, {0, 0, 0}, 0.160f, 0.158f, 1.08f, 1.36f, 40, 14, false, 0.86f);  // a breastplate, open down one side
    skin(0);
    m.Sub(10);
    for (int s = 0; s < 2; ++s) {  // sleeves with a lining 4 mm inside them
        const float sx = s ? -1.0f : 1.0f;
        for (int in = 0; in < 2; ++in) {
            const size_t from = m.p.size();
            const float r = in ? 0.066f : 0.070f;
            Grid(&m, 24, 12, [=](float u, float v) {
                const float a = 2 * kPi * u;
                return Snap(V3{sx * (0.24f + 0.24f * v), std::cos(a) * r, 1.41f + std::sin(a) * r});
            }, (in != 0) != (s != 0));
            skin(from);
        }
    }
    m.Sub(11);
    size_t from = m.p.size();
    Tube(&m, {0, 0, 0}, 0.215f, 0.150f, 0.62f, 1.00f, 48, 16, false);  // a skirt round both thighs
    skin(from);
    m.Sub(12);
    for (int s = 0; s < 2; ++s) {  // a guard before each shin
        from = m.p.size();
        const float cx = s ? -0.125f : 0.125f;
        Grid(&m, 10, 12, [=](float u, float v) {
            const float a = kPi * (1.1f + 0.8f * u);
            return Snap(V3{cx + std::cos(a) * 0.066f, std::sin(a) * 0.066f, 0.14f + 0.32f * v});
        });
        skin(from);
    }
    m.Sub(13);
    from = m.p.size();
    Tube(&m, {0, 0, 0}, 0.085f, 0.085f, 1.46f, 1.54f, 24, 4, false);  // a collar round the neck
    skin(from);
    m.Sub(14);
    return m;
}

Made ManHair() {
    Made m;
    Rng rng(9);
    for (int i = 0; i < 160; ++i) {  // cards, two triangles high by four long, from the scalp down
        const float a = rng.F(0.1f, kPi - 0.1f), h = rng.F(1.66f, 1.78f);
        const V3 root{std::cos(a) * 0.09f, std::sin(a) * 0.09f, h};
        const V3 side = V3{-std::sin(a), std::cos(a), 0.0f} * 0.008f;
        const float drop = rng.F(0.08f, 0.20f);
        const size_t from = m.p.size();
        Grid(&m, 1, 4, [=](float u, float v) { return root + side * (2 * u - 1) + V3{std::cos(a) * 0.02f * v, std::sin(a) * 0.02f * v, -drop * v}; });
        for (uint32_t v = static_cast<uint32_t>(from); v < m.p.size(); ++v) {
            m.j[4 * v] = 3;
        }
    }
    m.Sub(20);
    return m;
}

M34 Mul(const M34& a, const M34& b) {
    M34 r;
    for (int i = 0; i < 3; ++i) {
        for (int k = 0; k < 4; ++k) {
            r.m[i][k] = a.m[i][0] * b.m[0][k] + a.m[i][1] * b.m[1][k] + a.m[i][2] * b.m[2][k] + (k == 3 ? a.m[i][3] : 0.0f);
        }
    }
    return r;
}
M34 Turn(V3 axis, float angle, V3 at) {
    const float c = std::cos(angle), s = std::sin(angle), t = 1.0f - c;
    const V3 x = axis;
    M34 r;
    const float m[3][3] = {{t * x.x * x.x + c, t * x.x * x.y - s * x.z, t * x.x * x.z + s * x.y},
                           {t * x.x * x.y + s * x.z, t * x.y * x.y + c, t * x.y * x.z - s * x.x},
                           {t * x.x * x.z - s * x.y, t * x.y * x.z + s * x.x, t * x.z * x.z + c}};
    const float p[3] = {at.x, at.y, at.z};
    for (int i = 0; i < 3; ++i) {
        for (int k = 0; k < 3; ++k) r.m[i][k] = m[i][k];
        r.m[i][3] = p[i] - (m[i][0] * p[0] + m[i][1] * p[1] + m[i][2] * p[2]);
    }
    return r;
}

// Every joint turned at random, up to `most` radians, and the whole of him turned and moved.
std::vector<M34> RandomPose(Rng* rng, float most) {
    std::vector<M34> pal(kBoneCount);
    for (int b = 0; b < kBoneCount; ++b) {
        const M34 own = Turn(rng->Dir(), rng->F(-most, most), kBones[b].from);
        if (kBones[b].parent < 0) {
            M34 root = Turn(rng->Dir(), rng->F(-3.0f, 3.0f), {0, 0, 1});
            root.m[0][3] += rng->F(-5, 5);
            root.m[1][3] += rng->F(-5, 5);
            root.m[2][3] += rng->F(-1, 1);
            pal[b] = Mul(root, own);
        } else {
            pal[b] = Mul(pal[kBones[b].parent], own);
        }
    }
    return pal;
}

// --- What is checked of a piece ------------------------------------------------------------------------------------

struct Audit {
    double volume = 0.0, area = 0.0, capArea = 0.0;
    int open = 0;       // edges not used once each way
    int openCap = 0;    // of those, a cap's
    int overused = 0;   // the same way twice
    float weightOff = 0.0f, normalOff = 0.0f;
    float capOff = 0.0f;  // a cap's farthest vertex from the plane given
};

// All of a piece's meshes with `mask` bits set (the caps always), posed.
Audit Look(const mc::Body& b, const mc::Piece& p, const M34* pal, uint32_t mask = 0xFFFFFFFFu) {
    Audit a;
    struct Edge {
        uint32_t lo, hi;
        int dir;
        bool cap;
    };
    std::vector<Edge> edges;
    edges.reserve(p.index.size());
    V3 o{};
    bool first = true;
    for (const mc::Range& r : p.ranges) {
        const bool cap = r.mesh == b.capMesh;
        if (!cap && !(mask >> r.mesh & 1)) continue;
        const mc::Mesh& m = b.meshes[r.mesh];
        for (uint32_t i = 0; i < r.indexCount; i += 3) {
            V3 q[3];
            uint32_t w[3];
            for (int k = 0; k < 3; ++k) {
                const uint32_t v = p.index[r.firstIndex + i + k];
                q[k] = mc::Pose(m, v, pal);
                w[k] = m.weld[v];
                float sum = 0.0f;
                for (int e = 0; e < m.influences; ++e) sum += m.weight[v * m.influences + e];
                a.weightOff = std::max(a.weightOff, std::fabs(sum - 1.0f));
                const float* n = &m.attribute[static_cast<size_t>(v) * m.laneFloats];
                a.normalOff = std::max(a.normalOff, std::fabs(std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]) - 1.0f));
            }
            if (first) {
                o = q[0];
                first = false;
            }
            const V3 A = q[0] - o, B = q[1] - o, C = q[2] - o;
            a.volume += Dot(A, Cross(B, C)) / 6.0;
            const double s = 0.5 * Len(Cross(B - A, C - A));
            (cap ? a.capArea : a.area) += s;
            for (int k = 0; k < 3; ++k) {
                const uint32_t x = w[k], y = w[(k + 1) % 3];
                edges.push_back({std::min(x, y), std::max(x, y), x < y ? 1 : -1, cap});
            }
        }
    }
    std::sort(edges.begin(), edges.end(), [](const Edge& x, const Edge& y) { return x.lo != y.lo ? x.lo < y.lo : x.hi < y.hi; });
    for (size_t i = 0; i < edges.size();) {
        size_t k = i;
        int net = 0;
        bool cap = false;
        for (; k < edges.size() && edges[k].lo == edges[i].lo && edges[k].hi == edges[i].hi; ++k) net += edges[k].dir, cap = cap || edges[k].cap;
        a.open += std::abs(net);
        if (cap) a.openCap += std::abs(net);
        if (k - i > 2) ++a.overused;
        i = k;
    }
    return a;
}

bool NearRel(double a, double b, double rel, double abs_ = 1e-7) { return std::fabs(a - b) <= rel * std::max(std::fabs(a), std::fabs(b)) + abs_; }

mc::Body BodyOf(const std::vector<const Made*>& meshes, uint32_t joints, mc::Scratch* s, const mc::Options& o = {}) {
    std::vector<mc::MeshView> v;
    for (const Made* m : meshes) v.push_back(View(*m));
    mc::Body b;
    const char* why = "";
    const bool ok = mc::BuildBody(v.data(), static_cast<int>(v.size()), joints, o, s, &b, &why);
    if (!ok) std::printf("  build: %s\n", why);
    Check("build: the made-up body is taken", ok);
    return b;
}

const M34 kStill;

// Cuts piece 0 of a one-joint solid and checks what must always hold: closed, conserved, on the plane.
mc::CutReport CutSolid(const char* name, mc::Body* b, uint32_t id, const mc::Plane& plane, mc::Scratch* s,
                       const mc::Options& o = {}, bool expectClosed = true) {
    const mc::Piece* p = b->Find(id);
    const Audit before = Look(*b, *p, &kStill);
    mc::CutReport r;
    const mc::Status st = mc::Cut(b, id, plane, &kStill, 1, o, s, &r);
    if (st != mc::Status::Cut) return r;
    double volume = r.droppedVolume, area = 0.0;
    std::vector<uint32_t> all = r.above;
    all.insert(all.end(), r.below.begin(), r.below.end());
    char what[160];
    const float nl = Len(plane.normal);
    for (uint32_t c : all) {
        const mc::Piece* q = b->Find(c);
        const Audit a = Look(*b, *q, &kStill);
        volume += a.volume;
        area += a.area + a.capArea;
        if (expectClosed) {
            std::snprintf(what, sizeof(what), "%s: a piece is closed (%d open edges, %d of caps, %d doubled)", name, a.open, a.openCap, a.overused);
            Check(what, a.open == 0);
            std::snprintf(what, sizeof(what), "%s: its measured volume is its own (%.9f, %.9f)", name, q->volume, a.volume);
            Check(what, NearRel(q->volume, a.volume, 2e-3) && q->exact);
        }
        const bool above = std::find(r.above.begin(), r.above.end(), c) != r.above.end();
        const V3 mid = q->centre - plane.point;
        std::snprintf(what, sizeof(what), "%s: its centre of mass is on its side", name);
        Check(what, above ? Dot(mid, plane.normal) > -1e-4f * nl : Dot(mid, plane.normal) < 1e-4f * nl);
    }
    if (expectClosed) {
        std::snprintf(what, sizeof(what), "%s: the volume is conserved (%.9f, %.9f)", name, volume, before.volume);
        Check(what, NearRel(volume, before.volume, 1e-3));
        std::snprintf(what, sizeof(what), "%s: the surface is what it was and two caps (%.7f, %.7f + 2 x %.7f)", name, area, before.area + before.capArea, r.capArea);
        Check(what, NearRel(area + r.droppedArea, before.area + before.capArea + 2.0 * r.capArea, 2e-3));
    }
    return r;
}

void TestSolids(mc::Scratch* s) {
    mc::Options o;
    {
        const Made m = Sphere({0, 0, 1}, 0.2f, 24);
        mc::Body b = BodyOf({&m}, 1, s);
        Check("sphere: one shell, its seam welded", b.shells == 1 && Look(b, b.pieces[0], &kStill).open == 0);
        Check("sphere: measured in the build", b.pieces[0].exact && NearRel(b.pieces[0].volume, 4.0 / 3 * kPi * 0.008, 0.02) &&
                                                   Len(b.pieces[0].centre - V3{0, 0, 1}) < 1e-3f);
        const double i = 0.4 * b.pieces[0].volume * 0.04;
        Check("sphere: its inertia is a ball's", NearRel(b.pieces[0].inertia[0], i, 0.03) && NearRel(b.pieces[0].inertia[2], i, 0.03) &&
                                                     std::fabs(b.pieces[0].inertia[3]) < 0.01 * i);
        const mc::CutReport r = CutSolid("sphere", &b, 0, {{0.01f, 0.02f, 1.03f}, {0.3f, 0.2f, 1.0f}}, s);
        Check("sphere: one loop, two pieces", r.status == mc::Status::Cut && r.above.size() == 1 && r.below.size() == 1 &&
                                                  r.loops.size() == 1 && r.loops[0].fate == mc::Fate::Capped);
        // Its cap: flat, its edge distance 0 on the rim and near the radius in the middle.
        const mc::Mesh& c = b.meshes[b.capMesh];
        float deep = 0.0f, most = 0.0f;
        for (uint32_t v = 0; v < c.Vertices(); ++v) {
            deep = std::max(deep, c.attribute[v * mc::kCapLanes + mc::kCapEdge]);
            most = std::max(most, c.attribute[v * mc::kCapLanes + mc::kCapDepth]);
        }
        Check("sphere: the cap's depth rises to its middle", deep > 0.17f && deep < 0.2f && NearRel(most, 1.0, 1e-4));
    }
    {
        const Made m = Torus(0.3f, 0.08f, 20);
        mc::Body b = BodyOf({&m}, 1, s);
        mc::CutReport r = CutSolid("torus across", &b, 0, {{0, 0.01f, 0}, {0, 1, 0.1f}}, s);
        Check("torus across: two loops, two halves", r.loops.size() == 2 && r.above.size() == 1 && r.below.size() == 1);
        b = BodyOf({&m}, 1, s);
        r = CutSolid("torus flat", &b, 0, {{0, 0, 0.013f}, {0, 0, 1}}, s);
        Check("torus flat: a ring cap with a hole", r.loops.size() == 2 && r.above.size() == 1 && r.below.size() == 1 &&
                                                        NearRel(r.capArea, kPi * (0.379 * 0.379 - 0.221 * 0.221), 0.03));
        b = BodyOf({&m}, 1, s);
        r = CutSolid("torus twice across", &b, 0, {{0, 0.27f, 0}, {0.02f, 1, 0}}, s);
        Check("torus off the middle: the two arms stay one piece below", r.status == mc::Status::Cut && r.below.size() == 1);
    }
    {  // two prongs: a U cut across its arms is three pieces
        Made m;
        Grid(&m, 16, 40, [](float u, float v) {
            const float a = 2 * kPi * u, t = v * 3.0f, r = 0.05f;
            V3 c, n;
            if (t < 1.0f) c = {-0.2f, 0, 0.4f * (1 - t)}, n = {-1, 0, 0};
            else if (t < 2.0f) c = V3{-std::cos(kPi * (t - 1)) * 0.2f, 0, -std::sin(kPi * (t - 1)) * 0.2f}, n = V3{-std::cos(kPi * (t - 1)), 0, -std::sin(kPi * (t - 1))};
            else c = {0.2f, 0, 0.4f * (t - 2)}, n = {1, 0, 0};
            return Snap(c + n * (std::cos(a) * r) + V3{0, 1, 0} * (std::sin(a) * r));
        }, true);
        m.Sub(1);
        mc::Body b = BodyOf({&m}, 1, s);
        const mc::CutReport r = CutSolid("a U", &b, 0, {{0, 0, 0.2f}, {0.05f, 0, 1}}, s, o, false);
        Check("a U: its two arms are two pieces, the bend one", r.above.size() == 2 && r.below.size() == 1);
    }
    {  // an open cylinder: its wall's cut closes, so both parts are capped; its ends stay open
        Made m;
        Tube(&m, {0, 0, 0}, 0.1f, 0.1f, 0, 0.5f, 32, 10, false);
        m.Sub(1);
        mc::Body b = BodyOf({&m}, 1, s);
        const mc::CutReport r = CutSolid("open cylinder", &b, 0, {{0, 0, 0.21f}, {0.2f, 0, 1}}, s, o, false);
        Check("open cylinder: one cap", r.loops.size() == 1 && r.loops[0].fate == mc::Fate::Capped && r.capTriangles > 60);
        const mc::Piece* p = b.Find(r.below[0]);
        Check("open cylinder: its volume is estimated near the solid's", !p->exact && NearRel(p->volume, kPi * 0.01 * 0.21, 0.25));
        // Open along its length too: a sheet, left open.
        Made sheet;
        Tube(&sheet, {0, 0, 0}, 0.1f, 0.1f, 0, 0.5f, 32, 10, false, 0.6f);
        sheet.Sub(1);
        b = BodyOf({&sheet}, 1, s);
        const mc::CutReport q = CutSolid("a bent plate", &b, 0, {{0, 0, 0.21f}, {0.2f, 0, 1}}, s, o, false);
        Check("a bent plate: left open, no wild polygon", q.loops.size() == 1 && q.loops[0].fate == mc::Fate::LeftOpen && q.capTriangles == 0 && q.above.size() == 1);
        // A slit of 1 cm in a 60 cm round: closed over.
        Made slit;
        Tube(&slit, {0, 0, 0}, 0.1f, 0.1f, 0, 0.5f, 32, 10, false, 0.984f);
        slit.Sub(1);
        b = BodyOf({&slit}, 1, s);
        const mc::CutReport t = CutSolid("a slit tube", &b, 0, {{0, 0, 0.21f}, {0, 0, 1}}, s, o, false);
        Check("a slit tube: capped over its gap", t.loops.size() == 1 && t.loops[0].fate == mc::Fate::CappedGap && NearRel(t.loops[0].gap, 0.01, 0.05));
    }
    {  // a neck in a collar: the neck capped, the collar a wrapper; a lined collar: its ring capped as a thin shell
        Made neck = Sphere({0, 0, 0}, 0.06f, 16);
        for (V3& p : neck.p) p.z *= 5.0f;
        Made collar;
        Tube(&collar, {0, 0, 0}, 0.075f, 0.075f, -0.05f, 0.05f, 24, 4, false);
        collar.Sub(2);
        mc::Body b = BodyOf({&neck, &collar}, 1, s);
        mc::CutReport r = CutSolid("a collar", &b, 0, {{0, 0, 0.004f}, {0.1f, 0, 1}}, s, o, false);
        int wrap = 0, capped = 0;
        for (const auto& l : r.loops) wrap += l.fate == mc::Fate::Wrapper, capped += l.fate == mc::Fate::Capped;
        Check("a collar: the neck capped, the collar not, and each half stays with its neck", wrap == 1 && capped == 1 && r.above.size() == 1 && r.below.size() == 1);
        Made lined;
        Tube(&lined, {0, 0, 0}, 0.075f, 0.075f, -0.05f, 0.05f, 24, 4, false);
        Tube(&lined, {0, 0, 0}, 0.070f, 0.070f, -0.05f, 0.05f, 24, 4, true);
        lined.Sub(2);
        b = BodyOf({&neck, &lined}, 1, s);
        r = CutSolid("a lined collar", &b, 0, {{0, 0, 0.004f}, {0.1f, 0, 1}}, s, o, false);
        wrap = capped = 0;
        int hole = 0;
        for (const auto& l : r.loops) wrap += l.fate == mc::Fate::Wrapper, capped += l.fate == mc::Fate::Capped, hole += l.fate == mc::Fate::Hole;
        Check("a lined collar: two caps and a hole, the gap to the neck left", capped == 2 && hole == 1 && wrap == 0 &&
                  NearRel(r.capArea, kPi * (0.06 * 0.06 + 0.075 * 0.075 - 0.07 * 0.07), 0.03) && r.above.size() == 1);
        bool thin = false;
        for (const mc::Range& q : b.pieces[0].ranges) thin = thin || (q.mesh == b.capMesh && q.submesh == mc::kCapShell);
        Check("a lined collar: its ring is the thin kind", thin);
    }
}

// A body that is only armour: a front and a back plate with a hand's width between them, and nothing inside.
void TestHollow(mc::Scratch* s) {
    Made m;
    for (int half = 0; half < 2; ++half) {
        Grid(&m, 20, 12, [=](float u, float v) {
            const float a = kPi * (half + 0.12f + 0.76f * u);
            return Snap(V3{std::cos(a) * 0.17f, std::sin(a) * 0.12f, 0.6f * v});
        });
    }
    m.Sub(1);
    const mc::Plane plane{{0, 0, 0.31f}, {0.15f, 0.1f, 1}};
    mc::Body b = BodyOf({&m}, 1, s);
    mc::CutReport r;
    mc::Cut(&b, 0, plane, &kStill, 1, {}, s, &r);
    Check("hollow: by itself, both plates left open and nothing made up", r.status == mc::Status::Cut && r.capTriangles == 0 && r.loops.size() == 2);
    mc::Options o;
    o.core = true;
    b = BodyOf({&m}, 1, s, o);
    mc::Cut(&b, 0, plane, &kStill, 1, o, s, &r);
    int cores = 0;
    for (const auto& l : r.loops) cores += l.fate == mc::Fate::Core;
    Check("hollow: with Options::core, one face for the body", cores == 1 && r.capArea > 0.6 * kPi * 0.17 * 0.12 && r.capArea < kPi * 0.17 * 0.12);
    bool inside = true;
    const mc::Mesh& c = b.meshes[b.capMesh];
    for (uint32_t v = 0; v < c.Vertices(); ++v) {
        const float x = c.position[3 * v] / 0.17f, y = c.position[3 * v + 1] / 0.12f;
        inside = inside && x * x + y * y < 1.001f;
    }
    Check("hollow: the face goes to the plates and not past them", inside && c.Vertices() > 100);
    Check("hollow: it holds the plates of its side together", r.above.size() == 1 && r.below.size() == 1 && b.pieces[0].volume > 0.002f);
    const mc::Status again = mc::Cut(&b, r.below[0], {{0.01f, 0, 0.15f}, {1, 0.1f, 0.2f}}, &kStill, 1, o, s, &r);
    Check("hollow: a half of it again, lengthwise", again == mc::Status::Cut && r.above.size() == 1 && r.below.size() == 1);
    // A plate held off the body by 8 cm: it follows the same joint, so it stays; with a joint of its own it does not.
    Made ball = Sphere({0, 0, 0}, 0.1f, 14);
    for (V3& p : ball.p) p.z *= 3.0f;
    for (int own = 0; own < 2; ++own) {
        Made plate;
        Grid(&plate, 6, 6, [](float u, float v) { return Snap(V3{0.18f, (u - 0.5f) * 0.2f, 0.05f + 0.2f * v}); });
        plate.Sub(2);
        for (size_t v = 0; own && v < plate.p.size(); ++v) plate.j[4 * v] = 1;
        b = BodyOf({&ball, &plate}, 2, s);
        const M34 two[2];
        mc::Cut(&b, 0, {{0, 0, -0.05f}, {0, 0, 1}}, two, 2, {}, s, &r);
        Check(own ? "a plate on a joint of its own: a part of its own" : "a plate held off the body: the body's", r.above.size() == (own ? 2u : 1u) && r.below.size() == 1);
    }
}

void TestAwkwardPlanes(mc::Scratch* s) {
    mc::Options o;
    o.crumbSize = 0.0f;
    o.crumbArea = 0.0f;
    const Made box = Box({0.25f, 0.25f, 0.25f});
    {
        mc::Body b = BodyOf({&box}, 1, s);
        Check("in a face: missed", CutSolid("in a face", &b, 0, {{0, 0, 0.25f}, {0, 0, 1}}, s, o).status == mc::Status::Missed && b.pieces.size() == 1);
        Check("within the snap of a face: missed", CutSolid("by a face", &b, 0, {{0, 0, 0.24995f}, {0, 0, 1}}, s, o).status == mc::Status::Missed);
        Check("half a millimetre under a face", CutSolid("under a face", &b, 0, {{0, 0, 0.2495f}, {0, 0, 1}}, s, o).status == mc::Status::Cut);
    }
    {  // along the box's edges, corner to corner
        mc::Body b = BodyOf({&box}, 1, s);
        const mc::CutReport r = CutSolid("along edges", &b, 0, {{0, 0, 0}, {1, -1, 0}}, s, o);
        Check("along edges: two wedges, few new vertices", r.above.size() == 1 && r.below.size() == 1 && b.meshes[0].Vertices() < b.meshes[0].sourceVertices + 8);
        b = BodyOf({&box}, 1, s);
        Check("through three corners", CutSolid("three corners", &b, 0, {{0.25f, 0.25f, -0.25f}, {1, 1, 1}}, s, o).status == mc::Status::Cut);
        b = BodyOf({&box}, 1, s);
        Check("through one corner", CutSolid("one corner", &b, 0, {{0.25f, 0.25f, 0.25f}, {1, 1, 1}}, s, o).status == mc::Status::Missed);
    }
    {  // a grid's own planes: every vertex of a row in the plane, faces in the plane
        Made steps;
        // Two boxes, one on the other, sharing the plane z = 0 as faces of both: faces in the plane on each side.
        const Made top = Box({0.1f, 0.1f, 0.1f}), bottom = Box({0.25f, 0.25f, 0.1f});
        for (const Made* m : {&top, &bottom}) {
            const uint32_t base = static_cast<uint32_t>(steps.p.size());
            for (V3 p : m->p) steps.Add(p + V3{0, 0, m == &top ? 0.1f : -0.1f});
            for (uint32_t i : m->index) steps.index.push_back(base + i);
        }
        steps.Sub(1);
        mc::Body b = BodyOf({&steps}, 1, s);
        const mc::CutReport r = CutSolid("faces in the plane", &b, 0, {{0, 0, 0}, {0, 0, 1}}, s, o);
        Check("faces in the plane: each box has its own, no cap", r.status == mc::Status::Cut && r.capTriangles == 0 && r.above.size() == 1 && r.below.size() == 1);
        // A sphere cut on its equator's vertices, and through its poles' meridians.
        const Made ball = Sphere({0, 0, 0}, 0.25f, 16);
        b = BodyOf({&ball}, 1, s);
        const mc::CutReport q = CutSolid("the equator", &b, 0, {{0, 0, 0}, {0, 0, 1}}, s, o);
        Check("the equator: no new vertex but the caps'", q.status == mc::Status::Cut && q.loops.size() == 1);
        b = BodyOf({&ball}, 1, s);
        CutSolid("a meridian", &b, 0, {{0, 0, 0}, {0, 1, 0}}, s, o);
        // Then planes through random vertices, edges and faces of it.
        Rng rng(5);
        for (int i = 0; i < 200; ++i) {
            b = BodyOf({&ball}, 1, s);
            const uint32_t t = 3 * (rng.Next() % static_cast<uint32_t>(ball.index.size() / 3));
            const V3 a = ball.p[ball.index[t]], c = ball.p[ball.index[t + 1]], d = ball.p[ball.index[t + 2]];
            mc::Plane pl{a, rng.Dir()};
            if (i % 3 == 1 && Len(c - a) > 1e-4f) pl.normal = Cross(c - a, rng.Dir());   // along an edge
            if (i % 3 == 2) pl.normal = Cross(c - V3{0.01f, 0, 0}, a - V3{0.01f, 0, 0}), pl.point = {0.01f, 0, 0};  // through two and the middle
            if (Len(pl.normal) < 1e-5f) continue;
            (void)d;
            CutSolid("through vertices", &b, 0, pl, s, o);
        }
    }
    {  // a grazed ball: nothing changes
        const Made ball = Sphere({0, 0, 0}, 0.2f, 16);
        mc::Body b = BodyOf({&ball}, 1, s);
        const uint32_t v = b.meshes[0].Vertices();
        const size_t w = b.welds.size();
        const mc::CutReport r = CutSolid("grazed", &b, 0, {{0, 0, 0.1995f}, {0, 0, 1}}, s);
        Check("grazed: the ball stays whole, no vertex left behind", r.status == mc::Status::Grazed && b.pieces.size() == 1 &&
                                                                          b.pieces[0].id == 0 && b.meshes[0].Vertices() == v && b.welds.size() == w);
    }
    {  // two copies of every triangle, a sliver and a point: nothing falls over
        Made m = Sphere({0, 0, 0}, 0.2f, 12);
        const std::vector<uint32_t> once = m.index;
        m.index.insert(m.index.end(), once.begin(), once.end());
        m.Tri(3, 3, 9);
        m.Tri(4, 4, 4);
        m.subs.clear();
        m.Sub(1);
        mc::Body b = BodyOf({&m}, 1, s);
        const mc::CutReport r = CutSolid("doubled", &b, 0, {{0, 0, 0.01f}, {0, 0.2f, 1}}, s, {}, false);
        Check("doubled: the points left out, one cap", b.degenerate >= 2 && r.loops.size() == 1 && r.loops[0].fate == mc::Fate::Capped);
        // A cloth of two layers back to back: no cap, both sides two layers.
        Made cloth;
        const auto flat = [](float u, float v) { return V3{u * 0.5f, 0.0f, v * 0.5f}; };
        Grid(&cloth, 8, 8, flat);
        Grid(&cloth, 8, 8, flat, true);
        cloth.Sub(1);
        b = BodyOf({&cloth}, 1, s);
        const mc::CutReport q = CutSolid("a two-sided cloth", &b, 0, {{0, 0, 0.2f}, {0.3f, 0, 1}}, s, {}, false);
        Check("a two-sided cloth: two parts, no cap, no loop", q.above.size() == 1 && q.below.size() == 1 && q.capTriangles == 0);
        // A figure of eight: a tube whose cut crosses itself.
        Made eight;
        Grid(&eight, 48, 6, [](float u, float v) {
            const float a = 2 * kPi * u;
            return Snap(V3{0.2f * std::sin(a), 0.1f * std::sin(2 * a + 0.35f), 0.4f * v});
        });
        eight.Sub(1);
        b = BodyOf({&eight}, 1, s);
        const mc::CutReport e = CutSolid("a figure of eight", &b, 0, {{0, 0, 0.21f}, {0, 0, 1}}, s, {}, false);
        Check("a figure of eight: its outward half filled, or left; never more than it covers",
              e.status == mc::Status::Cut && e.capArea < 0.05f && e.loops.size() <= 2);
    }
}

void TestGarbage(mc::Scratch* s) {
    const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
    const Made good = Sphere({0, 0, 0}, 0.2f, 8);
    const char* why = "";
    mc::Body b;
    const auto taken = [&](const Made& m, uint32_t joints = 1) {
        const mc::MeshView v = View(m);
        return mc::BuildBody(&v, 1, joints, {}, s, &b, &why);
    };
    Check("garbage: the good one is taken", taken(good));
    Made m = good;
    m.p[5].y = nan;
    Check("garbage: a NaN vertex refused, with a reason", !taken(m) && std::strlen(why) > 0 && b.pieces.empty());
    m = good;
    m.p[5].x = 1e20f;
    Check("garbage: a vertex in the next country refused", !taken(m));
    m = good;
    m.w[8] = nan;
    Check("garbage: a NaN weight refused", !taken(m));
    m = good;
    m.j[8] = 7;
    Check("garbage: a joint past the last refused", !taken(m));
    m = good;
    m.a[9] = inf;
    Check("garbage: an infinite attribute refused", !taken(m));
    m = good;
    m.index[30] = 1u << 30;
    Check("garbage: an index past the vertices refused", !taken(m));
    m = good;
    m.subs[0].indexCount += 3;
    Check("garbage: a submesh past the indices refused", !taken(m));
    m = good;
    m.subs[0].firstIndex = 0xFFFFFFF0u;
    Check("garbage: a submesh that wraps round refused", !taken(m));
    m = good;
    for (float& w : m.w) w = 0.0f;
    Check("garbage: no weights at all: the first joint's", taken(m) && b.unweighted == static_cast<int>(m.p.size()));
    Check("garbage: no meshes, no joints", !mc::BuildBody(nullptr, 0, 1, {}, s, &b, &why) && !taken(good, 0));
    {
        const mc::MeshView v = View(good);
        mc::Options o;
        o.maxTriangles = 10;
        Check("garbage: too many triangles refused", !mc::BuildBody(&v, 1, 1, o, s, &b, &why));
    }
    taken(good);
    mc::CutReport r;
    M34 bad;
    bad.m[1][2] = nan;
    const mc::Plane pl{{0, 0, 0}, {0, 0, 1}};
    Check("garbage: a NaN palette refused", mc::Cut(&b, 0, pl, &bad, 1, {}, s, &r) == mc::Status::BadInput);
    Check("garbage: a NaN plane refused", mc::Cut(&b, 0, {{0, nan, 0}, {0, 0, 1}}, &kStill, 1, {}, s, &r) == mc::Status::BadInput);
    Check("garbage: a plane with no direction refused", mc::Cut(&b, 0, {{0, 0, 0}, {0, 0, 0}}, &kStill, 1, {}, s, &r) == mc::Status::BadInput);
    Check("garbage: no palette, a short one", mc::Cut(&b, 0, pl, nullptr, 1, {}, s, &r) == mc::Status::BadInput &&
                                                  mc::Cut(&b, 0, pl, &kStill, 0, {}, s, &r) == mc::Status::BadInput);
    Check("garbage: no such piece", mc::Cut(&b, 99, pl, &kStill, 1, {}, s, &r) == mc::Status::BadInput);
    M34 flat;  // a joint scaled to nothing: whatever comes, no NaN
    for (auto& row : flat.m) row[0] = row[1] = row[2] = 0.0f;
    mc::Cut(&b, 0, {{0, 0, 0}, {0, 0, 1}}, &flat, 1, {}, s, &r);
    Check("garbage: a flat joint cuts nothing", r.status == mc::Status::Missed && b.pieces.size() == 1);
    // The limits: refused, and the body as it was.
    mc::Options few;
    few.maxPieces = 1;
    Check("limits: too many pieces refused", mc::Cut(&b, 0, pl, &kStill, 1, few, s, &r) == mc::Status::TooManyPieces && b.pieces.size() == 1 &&
                                                 b.meshes[0].Vertices() == b.meshes[0].sourceVertices && b.meshes[b.capMesh].Vertices() == 0);
    mc::Options small;
    small.maxTriangles = 250;
    Check("limits: too many triangles refused", mc::Cut(&b, 0, pl, &kStill, 1, small, s, &r) == mc::Status::TooManyTriangles && b.pieces.size() == 1);
    mc::Options stop;
    stop.cancelled = [](void*) { return true; };
    Check("limits: cancelled, and as it was", mc::Cut(&b, 0, pl, &kStill, 1, stop, s, &r) == mc::Status::Cancelled && b.pieces.size() == 1 && b.pieces[0].id == 0);
    Check("limits: then it still cuts", mc::Cut(&b, 0, pl, &kStill, 1, {}, s, &r) == mc::Status::Cut && b.pieces.size() == 2);
    Check("drop: a piece let go", mc::Drop(&b, b.pieces[0].id) && b.pieces.size() == 1 && !mc::Drop(&b, 77));
}

// The caller's formats: 16-bit indices, clockwise faces, strides, eight joints; Extract gives them back.
void TestFormats(mc::Scratch* s) {
    const Made m = Sphere({0, 0, 0}, 0.2f, 12);
    struct V {
        V3 p;
        float junk;
        uint16_t j[8];
        float w[8];
    };
    std::vector<V> v(m.p.size());
    for (size_t i = 0; i < v.size(); ++i) {
        v[i] = {m.p[i], 1e30f, {1, 0, 1, 2, 0, 0, 0, 0}, {0.25f, 0.5f, 0.25f, 1.0f, 0, 0, 0, 0}};
    }
    std::vector<uint16_t> index;
    for (size_t i = 0; i < m.index.size(); i += 3) {
        index.insert(index.end(), {static_cast<uint16_t>(m.index[i]), static_cast<uint16_t>(m.index[i + 2]), static_cast<uint16_t>(m.index[i + 1])});
    }
    mc::MeshView w;
    w.positions = &v[0].p;
    w.positionStride = w.jointStride = w.weightStride = sizeof(V);
    w.vertexCount = static_cast<uint32_t>(v.size());
    w.joints = v[0].j;
    w.weights = v[0].w;
    w.influences = 8;
    w.indices = index.data();
    w.indexCount = static_cast<uint32_t>(index.size());
    w.clockwise = true;
    mc::Body b;
    const char* why = "";
    Check("formats: taken", mc::BuildBody(&w, 1, 3, {}, s, &b, &why));
    Check("formats: repeats added, weights summed to one", b.meshes[0].joint[0] == 2 && std::fabs(b.meshes[0].weight[0] - 0.5f) < 1e-6f &&
                                                               std::fabs(b.meshes[0].weight[1] - 0.25f) < 1e-6f && b.meshes[0].weight[3] == 0.0f);
    Check("formats: stored outwards", b.pieces[0].volume > 0.03f && b.pieces[0].exact);
    const M34 pal[3];
    mc::CutReport r;
    Check("formats: cut", mc::Cut(&b, 0, {{0, 0, 0.03f}, {0, 0, 1}}, pal, 3, {}, s, &r) == mc::Status::Cut);
    mc::Extracted e;
    mc::Extract(b, *b.Find(r.above[0]), 0, &e);
    double volume = 0.0;
    for (size_t i = 0; i < e.index.size(); i += 3) {
        const V3 p = mc::Pose(b.meshes[0], e.source[e.index[i]], pal), q = mc::Pose(b.meshes[0], e.source[e.index[i + 1]], pal),
                 t = mc::Pose(b.meshes[0], e.source[e.index[i + 2]], pal);
        volume += Dot(p, Cross(q, t)) / 6.0;
    }
    Check("formats: Extract: its own vertices only, turned back clockwise", volume < -0.005 && e.source.size() < v.size() && e.ranges.size() == 1);
}

// --- The man ------------------------------------------------------------------------------------------------------

struct Man {
    Made skin, armour, hair;
    explicit Man(float cell) : skin(ManSkin(cell)), armour(ManArmour()), hair(ManHair()) {}
};

void TestPoses(const Man& man, mc::Scratch* s, bool verbose) {
    const mc::Body whole = BodyOf({&man.skin}, kBoneCount, s);
    Check("the man: his skin is one closed shell", whole.shells == 1 && Look(whole, whole.pieces[0], std::vector<M34>(kBoneCount).data()).open == 0);
    Rng rng(77);
    int cuts = 0, pieces = 0, loops = 0, rigid = 0, solved = 0, closed = 0, crossed = 0;
    double worstVolume = 0.0, worstPlane = 0.0, worstBend = 0.0, worstOwn = 0.0;
    for (int i = 0; i < 200; ++i) {
        mc::Body b = whole;
        const std::vector<M34> pal = RandomPose(&rng, 0.9f);
        const V3 at = mc::Pose(b.meshes[0], rng.Next() % b.meshes[0].Vertices(), pal.data());
        const mc::Plane plane{at, rng.Dir()};
        const Audit before = Look(b, b.pieces[0], pal.data());
        mc::CutReport r;
        const mc::Status st = mc::Cut(&b, 0, plane, pal.data(), kBoneCount, {}, s, &r);
        if (st == mc::Status::Missed || st == mc::Status::Grazed) continue;
        Check("200 poses: cut", st == mc::Status::Cut);
        ++cuts;
        pieces += static_cast<int>(b.pieces.size());
        loops += static_cast<int>(r.loops.size());
        rigid += r.rigid;
        solved += r.solved;
        for (const auto& l : r.loops) Check("200 poses: every line of a closed skin is capped or a hole", l.fate == mc::Fate::Capped || l.fate == mc::Fate::Hole || l.fate == mc::Fate::TooSmall);
        double volume = r.droppedVolume, area = r.droppedArea;
        int cross = 0;
        for (const auto& l : r.loops) cross += l.crossings;
        crossed += cross > 0;
        for (const mc::Piece& p : b.pieces) {
            const Audit a = Look(b, p, pal.data());
            char what[120];
            std::snprintf(what, sizeof(what), "200 poses: pose %d: no crack (%d open edges)", i, a.open);
            Check(what, a.open == 0 || cross > 0);
            closed += a.open == 0;
            Check("200 poses: the weights sum to one", a.weightOff < 1e-4f);
            Check("200 poses: the normals are unit", a.normalOff < 1e-3f);
            volume += a.volume;
            area += a.area + a.capArea;
        }
        worstVolume = std::max(worstVolume, std::fabs(volume - before.volume) / before.volume);
        Check("200 poses: the volume is conserved", NearRel(volume, before.volume, cross ? 5e-3 : 1e-4));
        Check("200 poses: the surface is conserved", NearRel(area, before.area + 2 * r.capArea, 1e-3));
        // Every new vertex on the plane, in this pose, by its own weights; and near its neighbours' in another.
        const mc::Mesh& m = b.meshes[0];
        for (uint32_t v = m.sourceVertices; v < m.Vertices(); ++v) {
            worstPlane = std::max(worstPlane, static_cast<double>(std::fabs(Dot(mc::Pose(m, v, pal.data()) - at, plane.normal))));
        }
        const std::vector<M34> other = RandomPose(&rng, 0.5f);
        for (size_t k = 0; k < man.skin.index.size(); ++k) {  // what the skin's own edges do between these poses
            const uint32_t p = man.skin.index[k], q = man.skin.index[k % 3 == 2 ? k - 2 : k + 1];
            worstOwn = std::max(worstOwn, static_cast<double>(Len(mc::Pose(m, p, other.data()) - mc::Pose(m, q, other.data())) -
                                                              Len(mc::Pose(m, p, pal.data()) - mc::Pose(m, q, pal.data()))));
        }
        for (const mc::Piece& p : b.pieces) {
            for (const mc::Range& q : p.ranges) {
                if (q.mesh != 0) continue;
                for (uint32_t k = 0; k < q.indexCount; k += 3) {
                    const uint32_t* t = &p.index[q.firstIndex + k];
                    if (t[0] < m.sourceVertices && t[1] < m.sourceVertices && t[2] < m.sourceVertices) continue;
                    for (int e = 0; e < 3; ++e) {
                        const float was = Len(mc::Pose(m, t[e], pal.data()) - mc::Pose(m, t[(e + 1) % 3], pal.data()));
                        const float now = Len(mc::Pose(m, t[e], other.data()) - mc::Pose(m, t[(e + 1) % 3], other.data()));
                        worstBend = std::max(worstBend, static_cast<double>(now - was));
                    }
                }
            }
        }
    }
    std::printf("200 poses: %d cuts, %d pieces (%d closed), %d cap lines (%d cuts with one that crosses itself), %d places solved, %d on one joint; "
                "volume off by %.6f%% at worst, new vertices off the plane by %.4f mm, an edge at the cut stretched by %.1f mm at worst in "
                "another pose (the skin's own: %.1f mm)\n",
                cuts, pieces, closed, loops, crossed, solved, rigid, worstVolume * 100.0, worstPlane * 1000.0, worstBend * 1000.0, worstOwn * 1000.0);
    Check("200 poses: few folded into themselves", crossed < 25);
    Check("200 poses: most planes cut", cuts > 150);
    Check("200 poses: the new vertices are on the plane (0.02 mm)", worstPlane < 2e-5);
    Check("200 poses: and still skin like their neighbours", worstBend < 1.05 * worstOwn);
    (void)verbose;
}

// The dressed man: what he wears stays with what it is over.
void TestDressed(const Man& man, mc::Scratch* s) {
    const mc::Body whole = BodyOf({&man.skin, &man.armour, &man.hair}, kBoneCount, s);
    const std::vector<M34> still(kBoneCount);
    const auto count = [&](const mc::Body& b, uint32_t id, uint32_t mesh, uint32_t material) {
        uint32_t n = 0;
        const mc::Piece* p = b.Find(id);
        for (const mc::Range& r : p->ranges) n += r.mesh == mesh && b.meshes[mesh].material[r.submesh] == material ? r.indexCount / 3 : 0;
        return n;
    };
    const auto show = [&](const char* name, const mc::Body& b, const mc::CutReport& r) {
        std::printf("dressed: %s: %s, %zu above, %zu below, %d merged, %d dropped (%.1f cm2);", name, mc::StatusName(r.status), r.above.size(),
                    r.below.size(), r.merged, r.dropped, r.droppedArea * 1e4);
        int f[mc::kFates] = {};
        for (const auto& l : r.loops) ++f[static_cast<int>(l.fate)];
        for (int k = 0; k < mc::kFates; ++k) {
            if (f[k]) std::printf(" %d %s", f[k], mc::FateName(static_cast<mc::Fate>(k)));
        }
        std::printf("\n");
        if (g_talk) {
            for (const auto& l : r.loops) {
                std::printf("    %s mesh %u material %u, %d edges, %.1f cm, %.1f cm2, gap %.1f cm\n", mc::FateName(l.fate), l.mesh, l.material, l.edges, l.length * 100, l.area * 1e4, l.gap * 100);
            }
            for (const mc::Piece& p : b.pieces) {
                std::printf("    piece %u: %zu triangles, %.3f l, %.0f cm2:", p.id, p.index.size() / 3, p.volume * 1000, p.area * 1e4);
                for (const mc::Range& q : p.ranges) std::printf(" %u/%u x %u", q.mesh, b.meshes[q.mesh].material[q.submesh], q.indexCount / 3);
                std::printf("\n");
            }
        }
    };
    mc::CutReport r;
    {
        mc::Body b = whole;
        mc::Cut(&b, 0, {{0, 0, 1.25f}, {0.15f, 0, 1}}, still.data(), kBoneCount, {}, s, &r);
        show("the chest", b, r);
        Check("dressed: the chest: two pieces, each with its half of the breastplate", r.above.size() == 1 && r.below.size() == 1 &&
                  count(b, r.above[0], 1, 10) > 100 && count(b, r.below[0], 1, 10) > 100);
        Check("dressed: the chest: the hair with the head, the skirt with the legs", count(b, r.above[0], 2, 20) == 160 * 8 && count(b, r.below[0], 1, 12) == 48 * 16 * 2);
        const mc::Piece* up = b.Find(r.above[0]);
        bool head = false, foot = false;
        for (const auto& j : up->joints) head = head || (j.joint == 3 && j.kept > 0.99f), foot = foot || j.joint == 12;
        Check("dressed: the chest: the joints it owns", head && !foot);
    }
    {
        mc::Body b = whole;
        mc::Cut(&b, 0, {{0, 0, 0.75f}, {0, 0, 1}}, still.data(), kBoneCount, {}, s, &r);
        show("both thighs in the skirt", b, r);
        Check("dressed: both thighs: the skirt does not tie the legs together", r.above.size() == 1 && r.below.size() == 2 && r.dropped == 0);
        Check("dressed: both thighs: the skirt's rest goes with one leg", count(b, r.below[0], 1, 12) + count(b, r.below[1], 1, 12) > 300 &&
                  (count(b, r.below[0], 1, 12) == 0 || count(b, r.below[1], 1, 12) == 0));
        Check("dressed: both thighs: each shin guard with its own shin", count(b, r.below[0], 1, 13) == 240 && count(b, r.below[1], 1, 13) == 240);
    }
    {  // both arms at once, forearms severed on the torso's side of the plane: a pose with the forearms folded back
        mc::Body b = whole;
        std::vector<M34> pal(kBoneCount);
        pal[5] = pal[6] = Turn({0, 0, 1}, 2.3f, kBones[5].from);
        pal[8] = pal[9] = Turn({0, 0, 1}, -2.3f, kBones[8].from);
        mc::Cut(&b, 0, {{0.36f, 0, 1.41f}, {1, 0, 0}}, pal.data(), kBoneCount, {}, s, &r);
        show("a folded arm", b, r);
        // The plane crosses his upper arm and the forearm that comes back past it: elbow beyond; torso and hand this side.
        Check("dressed: a folded arm: the elbow is one, the torso and the hand two", r.above.size() == 1 && r.below.size() == 2);
        int sleeves = 0;
        for (uint32_t id : r.above) sleeves += count(b, id, 1, 11) > 20;
        Check("dressed: a folded arm: the sleeve's rest with the elbow", sleeves == 1);
    }
    {
        mc::Body b = whole;
        mc::Cut(&b, 0, {{0, 0, 1.50f}, {0.03f, 0.04f, 1}}, still.data(), kBoneCount, {}, s, &r);
        show("the neck in its collar", b, r);
        Check("dressed: the neck: a head and a body", r.above.size() == 1 && r.below.size() == 1);
        Check("dressed: the neck: nearly all his hair with the head", count(b, r.above[0], 2, 20) > 1000);
    }
}

// Twelve strokes in a row, each in a new pose, each through the largest piece left; then every piece once more.
void TestBamboo(const Man& man, mc::Scratch* s) {
    mc::Options o;
    mc::Body b = BodyOf({&man.skin}, kBoneCount, s);
    Rng rng(31);
    int cuts = 0, tries = 0, open = 0;
    while (cuts < 12 && ++tries < 60) {
        const mc::Piece* big = &b.pieces[0];
        for (const mc::Piece& p : b.pieces) big = p.volume > big->volume ? &p : big;
        const uint32_t id = big->id;
        const std::vector<M34> pal = RandomPose(&rng, 0.35f);
        // Through the middle of it as it lies now.
        V3 mid{};
        size_t n = 0;
        for (const mc::Range& r : big->ranges) {
            for (uint32_t i = 0; i < r.indexCount; i += 7) mid = mid + mc::Pose(b.meshes[r.mesh], big->index[r.firstIndex + i], pal.data()), ++n;
        }
        mid = mid * (1.0f / n);
        const Audit before = Look(b, *big, pal.data());
        mc::CutReport r;
        if (mc::Cut(&b, id, {mid, rng.Dir()}, pal.data(), kBoneCount, o, s, &r) != mc::Status::Cut) continue;
        ++cuts;
        double volume = r.droppedVolume;
        for (const auto* side : {&r.above, &r.below}) {
            for (uint32_t c : *side) {
                const Audit a = Look(b, *b.Find(c), pal.data());
                volume += a.volume;
                open += a.open;
                Check("bamboo: the weights sum to one", a.weightOff < 1e-4f);
            }
        }
        char what[120];
        std::snprintf(what, sizeof(what), "bamboo: stroke %d: the volume is conserved (%.7f of %.7f)", cuts, volume, before.volume);
        Check(what, NearRel(volume, before.volume, 2e-3));
    }
    const size_t after = b.pieces.size();
    std::printf("bamboo: %d strokes, %zu pieces, %u triangles, %d open edges\n", cuts, after, b.Triangles(), open);
    Check("bamboo: twelve strokes, 13 pieces or more", cuts == 12 && after >= 13);
    Check("bamboo: no crack in any of them", open == 0);
    // Each piece again.
    o.maxPieces = 200;
    std::vector<uint32_t> ids;
    for (const mc::Piece& p : b.pieces) ids.push_back(p.id);
    int again = 0;
    open = 0;
    const std::vector<M34> pal = RandomPose(&rng, 0.2f);
    for (uint32_t id : ids) {
        const mc::Piece* p = b.Find(id);
        V3 mid{};
        size_t n = 0;
        for (const mc::Range& r : p->ranges) {
            for (uint32_t i = 0; i < r.indexCount; i += 7) mid = mid + mc::Pose(b.meshes[r.mesh], p->index[r.firstIndex + i], pal.data()), ++n;
        }
        const Audit before = Look(b, *p, pal.data());
        mc::CutReport r;
        const mc::Status st = mc::Cut(&b, id, {mid * (1.0f / n), rng.Dir()}, pal.data(), kBoneCount, o, s, &r);
        if (st != mc::Status::Cut) continue;
        ++again;
        double volume = r.droppedVolume;
        for (const auto* side : {&r.above, &r.below}) {
            for (uint32_t c : *side) {
                const Audit a = Look(b, *b.Find(c), pal.data());
                volume += a.volume;
                open += a.open;
            }
        }
        Check("bamboo: a piece again: its volume is conserved", NearRel(volume, before.volume, 5e-3, 1e-6));
    }
    std::printf("bamboo: %d of %zu pieces cut again, into %zu; %d open edges\n", again, after, b.pieces.size(), open);
    Check("bamboo: nearly every piece can be cut again", again + 1 >= static_cast<int>(after));
    Check("bamboo: and is closed again", open == 0);
}

void TestSame(const Man& man, mc::Scratch* s) {
    const auto run = [&](mc::Scratch* with) {
        mc::Body b = BodyOf({&man.skin, &man.armour, &man.hair}, kBoneCount, with);
        Rng rng(4);
        for (int i = 0; i < 4; ++i) {
            const std::vector<M34> pal = RandomPose(&rng, 0.4f);
            mc::CutReport r;
            const mc::Piece& p = b.pieces[rng.Next() % b.pieces.size()];
            const V3 at = mc::Pose(b.meshes[p.ranges[0].mesh], p.index[p.index.size() / 2 / 3 * 3 < p.ranges[0].indexCount ? p.index.size() / 6 * 3 : 0], pal.data());
            mc::Cut(&b, p.id, {at, rng.Dir()}, pal.data(), kBoneCount, {}, with, &r);
        }
        return b;
    };
    mc::Scratch fresh;
    const mc::Body a = run(s), b = run(&fresh);
    bool same = a.pieces.size() == b.pieces.size() && a.welds.size() == b.welds.size() && a.pieces.size() > 2;
    for (size_t i = 0; same && i < a.pieces.size(); ++i) {
        same = a.pieces[i].index == b.pieces[i].index && a.pieces[i].id == b.pieces[i].id && a.pieces[i].volume == b.pieces[i].volume;
    }
    for (size_t i = 0; same && i < a.meshes.size(); ++i) same = a.meshes[i].position == b.meshes[i].position && a.meshes[i].weight == b.meshes[i].weight;
    Check("deterministic: a used scratch and a new one give the same body, bit for bit", same);
}

void TestCost(mc::Scratch* s) {
    const Man man(0.0168f);
    const double t0 = OwnMs();
    const mc::Body whole = BodyOf({&man.skin, &man.armour, &man.hair}, kBoneCount, s);
    const double build = OwnMs() - t0;
    Rng rng(8);
    std::vector<double> ms;
    mc::Body b;
    double small = 0.0;
    int smalls = 0;
    for (int i = 0; i < 24; ++i) {
        b = whole;
        const std::vector<M34> pal = RandomPose(&rng, 0.6f);
        const V3 at = mc::Pose(b.meshes[0], rng.Next() % b.meshes[0].Vertices(), pal.data());
        mc::CutReport r;
        double t = OwnMs();
        const mc::Status st = mc::Cut(&b, 0, {at, rng.Dir()}, pal.data(), kBoneCount, {}, s, &r);
        if (st != mc::Status::Cut) continue;
        ms.push_back(OwnMs() - t);
        // The smallest piece again: a stroke through a piece on the ground.
        const mc::Piece* p = &b.pieces[0];
        for (const mc::Piece& q : b.pieces) p = q.index.size() < p->index.size() ? &q : p;
        const V3 mid = mc::Pose(b.meshes[p->ranges[0].mesh], p->index[0], pal.data());
        const uint32_t id = p->id;
        t = OwnMs();
        mc::Cut(&b, id, {mid, rng.Dir()}, pal.data(), kBoneCount, {}, s, &r);
        small += OwnMs() - t;
        ++smalls;
    }
    std::sort(ms.begin(), ms.end());
    std::printf("cost: %u triangles in %d shells: the build %.1f ms (once a body); a cut %.1f ms (median of %zu; best %.1f, worst %.1f); "
                "a cut of its smallest piece %.1f ms on average (the thread's own time)\n",
                whole.Triangles(), whole.shells, build, ms[ms.size() / 2], ms.size(), ms.front(), ms.back(), small / std::max(1, smalls));
    Check("cost: about 60,000 triangles", whole.Triangles() > 50000 && whole.Triangles() < 75000);
    Check("cost: a cut within 50 ms of its own time", ms[ms.size() / 2] < 50.0);
}

// --- Pictures ------------------------------------------------------------------------------------------------------

// Every piece posed and pushed away from the middle; caps by their depth: skin, fat, flesh, and a pale middle.
void AddPiece(const mc::Body& b, const mc::Piece& p, const M34* pal, V3 push, const std::function<void(const mc::Range&, uint8_t[3])>& colour,
              std::vector<picture::Tri>* out) {
    for (const mc::Range& r : p.ranges) {
        const mc::Mesh& m = b.meshes[r.mesh];
        uint8_t c[3] = {200, 160, 130};
        colour(r, c);
        for (uint32_t i = 0; i < r.indexCount; i += 3) {
            picture::Tri t;
            float edge[3] = {}, depth[3] = {};
            V3 q[3];
            for (int k = 0; k < 3; ++k) {
                const uint32_t v = p.index[r.firstIndex + i + k];
                q[k] = mc::Pose(m, v, pal) + push;
                if (r.mesh == b.capMesh) {
                    edge[k] = m.attribute[static_cast<size_t>(v) * m.laneFloats + mc::kCapEdge];
                    depth[k] = m.attribute[static_cast<size_t>(v) * m.laneFloats + mc::kCapDepth];
                }
            }
            if (r.mesh != b.capMesh) {
                for (int k = 0; k < 3; ++k) {
                    t.p[k] = q[k];
                    std::memcpy(t.rgb[k], c, 3);
                }
                out->push_back(t);
                continue;
            }
            // Divided, so the rings show as a shader would draw them.
            constexpr int N = 6;
            const auto at = [&](int u, int v, picture::Tri* o, int k) {
                const float fu = static_cast<float>(u) / N, fv = static_cast<float>(v) / N, fw = 1.0f - fu - fv;
                o->p[k] = q[0] * fw + q[1] * fu + q[2] * fv;
                const float e = edge[0] * fw + edge[1] * fu + edge[2] * fv, d = depth[0] * fw + depth[1] * fu + depth[2] * fv;
                static constexpr uint8_t kSkin[3] = {232, 190, 160}, kFat[3] = {240, 214, 150}, kFlesh[3] = {178, 44, 44}, kDeep[3] = {226, 214, 196},
                                         kCloth[3] = {90, 70, 60};
                const uint8_t* s = r.submesh == mc::kCapShell ? kCloth : e < 0.0025f ? kSkin : e < 0.007f ? kFat : d > 0.78f && e > 0.018f ? kDeep : kFlesh;
                std::memcpy(o->rgb[k], s, 3);
            };
            for (int u = 0; u < N; ++u) {
                for (int v = 0; u + v < N; ++v) {
                    at(u, v, &t, 0);
                    at(u + 1, v, &t, 1);
                    at(u, v + 1, &t, 2);
                    out->push_back(t);
                    if (u + v + 1 < N) {
                        at(u + 1, v, &t, 0);
                        at(u + 1, v + 1, &t, 1);
                        at(u, v + 1, &t, 2);
                        out->push_back(t);
                    }
                }
            }
        }
    }
}

void MadePicture(const char* path, mc::Scratch* s) {
    const Man man(0.012f);
    mc::Body b = BodyOf({&man.skin, &man.armour, &man.hair}, kBoneCount, s);
    std::vector<M34> pal(kBoneCount);
    pal[4] = Turn({0, 1, 0}, 0.75f, kBones[4].from);
    pal[5] = pal[6] = Mul(pal[4], Turn({0, 1, 0}, 0.35f, kBones[5].from));
    pal[7] = Turn({0, 1, 0}, -0.55f, kBones[7].from);
    pal[8] = pal[9] = Mul(pal[7], Turn({0, 1, 0}, -0.7f, kBones[8].from));
    const auto cut = [&](V3 at, V3 n) {  // each stroke through every piece it meets
        std::vector<uint32_t> ids;
        for (const mc::Piece& p : b.pieces) ids.push_back(p.id);
        for (uint32_t id : ids) {
            mc::CutReport r;
            mc::Cut(&b, id, {at, n}, pal.data(), kBoneCount, {}, s, &r);
        }
    };
    cut({0, 0, 1.22f}, {0.55f, -0.25f, 1.0f});
    cut({0, 0, 1.51f}, {-0.2f, -0.3f, 1.0f});
    cut({0, 0, 0.72f}, {-0.25f, -0.35f, 1.0f});
    cut({0, 0, 0.36f}, {0.2f, -0.35f, 1.0f});
    cut({0, 0, 0.98f}, {-0.35f, -0.3f, 1.0f});
    std::vector<picture::Tri> tris;
    for (const mc::Piece& p : b.pieces) {
        const V3 from{0, 0, 1.0f}, d = p.centre - from;
        AddPiece(b, p, pal.data(), {d.x * 0.45f, 0, d.z * 0.62f}, [&](const mc::Range& r, uint8_t c[3]) {
            static constexpr uint8_t kSkin[3] = {214, 170, 140}, kIron[3] = {84, 96, 120}, kSleeve[3] = {70, 110, 96}, kSkirt[3] = {120, 84, 60},
                                     kGuard[3] = {84, 96, 120}, kHair[3] = {44, 36, 34};
            const uint32_t mat = b.meshes[r.mesh].material[r.submesh];
            std::memcpy(c, mat == 1 ? kSkin : mat == 10 || mat == 14 ? kIron : mat == 11 ? kSleeve : mat == 12 ? kSkirt : mat == 13 ? kGuard : kHair, 3);
        }, &tris);
    }
    const bool ok = picture::Write(path, tris, 900, 1000, 18.0f, 16.0f);
    std::printf("picture: %zu pieces: %s %s\n", b.pieces.size(), path, ok ? "written" : "NOT written");
}

}  // namespace

void InstallRun(const std::string& dir, const std::string& dump, int look, mc::Scratch* s);

#include "mesh_cut_install.h"

int main(int argc, char** argv) {
    std::string install, dump, picture;
    int look = -1;
    for (int i = 1; i + 1 < argc; i += 2) {
        const std::string a = argv[i];
        if (a == "--install") install = argv[i + 1];
        if (a == "--dump") dump = argv[i + 1];
        if (a == "--picture") picture = argv[i + 1];
        if (a == "--look") look = std::atoi(argv[i + 1]);
        if (a == "--talk") g_talk = std::atoi(argv[i + 1]) != 0;
        if (a == "--core") g_core = std::atoi(argv[i + 1]) != 0;
    }
    mc::Scratch s;
    if (!picture.empty()) {
        MadePicture(picture.c_str(), &s);
    } else if (!install.empty()) {
        InstallRun(install, dump, look, &s);
    } else {
        const auto t = std::chrono::steady_clock::now();
        TestSolids(&s);
        TestHollow(&s);
        TestAwkwardPlanes(&s);
        TestGarbage(&s);
        TestFormats(&s);
        const Man man(0.027f);
        TestPoses(man, &s, false);
        TestDressed(man, &s);
        TestBamboo(man, &s);
        TestSame(man, &s);
        TestCost(&s);
        std::printf("the run: %.1f s\n", Ms(t) / 1000.0);
    }
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
