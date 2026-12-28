// Offline checks for whole-body slicing's draw, the pure part: src/render/SlicePieces.h (the game's vertex layouts,
// the palette of pieces), src/render/SliceHalve.h (the proof's cutter) and src/game/SliceDraw.h's rules.
//   build\bin\slice_pieces_selftest.exe [GhostOfTsushima.exe] [a dump of meshes from the player's own copy (TestDump)]

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <string>
#include <tuple>

#include "game/Decap.h"
#include "game/SliceDraw.h"
#include "render/SliceCut.h"
#include "render/SliceHalve.h"
#include "slice_test_body.h"

using namespace tsv::slicedraw;

namespace {

using TestCutList = std::vector<std::pair<std::array<float, 3>, std::array<float, 3>>>;

int g_checks = 0, g_failures = 0;
void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    }
}
double Now() {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

struct Loaded {
    std::vector<testbody::Source> source;
    std::vector<RawMesh> raw;
    std::vector<Decoded> parts;
    std::vector<CutMesh> cuts;
    int bound = 0, lost = 0;
};
Loaded LoadBody() {
    Loaded b;
    b.source = testbody::Make();
    for (const auto& s : b.source) {
        RawMesh r;
        const char* why = nullptr;
        Check("body: a mesh in the game's layout loads", testbody::Load(s, &r, &why));
        Decoded d;
        Decode(r, testbody::kJoints, &d);
        b.cuts.push_back(Whole(r, 0));
        b.raw.push_back(std::move(r));
        b.parts.push_back(std::move(d));
    }
    b.bound = Rebind(&b.parts, &b.lost);
    return b;
}

// A packed vertex as the game's shader places it: its joints' rows, joint 0 with what the others leave.
void ShaderPlace(const RawMesh& m, const Packed& p, uint32_t v, const float* rows, float out[3]) {
    const auto at = [&](size_t s) {
        const Block& b = p.blocks[static_cast<size_t>(p.streams[s].block)];
        return b.bytes.data() + static_cast<size_t>(v) * b.stride + p.streams[s].offset;
    };
    float bind[3];
    for (int k = 0; k < 3; ++k) bind[k] = static_cast<float>(detail::Get<int16_t>(at(0) + 2 * k)) / 32767.0f * m.scale + m.offset[k];
    const uint8_t* w = at(static_cast<size_t>(m.skinFirst) + 1);
    float ws[4] = {1.0f, w[0] / 255.0f, w[1] / 255.0f, w[2] / 255.0f};
    ws[0] -= ws[1] + ws[2] + ws[3];
    out[0] = out[1] = out[2] = 0.0f;
    for (int k = 0; k < 4; ++k) {
        const int32_t row = tsv::decap::ShaderRow(77, detail::Get<int16_t>(at(static_cast<size_t>(m.skinFirst)) + 2 * k));
        const float* r = rows + static_cast<size_t>(row) * kRowFloats;
        for (int i = 0; i < 3; ++i) out[i] += ws[k] * (r[i * 4] * bind[0] + r[i * 4 + 1] * bind[1] + r[i * 4 + 2] * bind[2] + r[i * 4 + 3]);
    }
}

// One number a place: two places within 0.002 cm are one (a cap's rim and the skin's edge, cut again apart from each
// other, differ by a rounding).
struct Places {
    std::map<std::tuple<long long, long long, long long>, std::vector<std::pair<int, std::array<float, 3>>>> cells;
    int count = 0;
    int Of(const float p[3]) {
        long long c[3];
        for (int k = 0; k < 3; ++k) c[k] = std::llround(p[k] * 20.0f);
        for (int n = 0; n < 27; ++n) {
            const auto it = cells.find({c[0] + n % 3 - 1, c[1] + n / 3 % 3 - 1, c[2] + n / 9 - 1});
            if (it == cells.end()) continue;
            for (const auto& q : it->second) {
                if (std::fabs(q.second[0] - p[0]) + std::fabs(q.second[1] - p[1]) + std::fabs(q.second[2] - p[2]) < 0.002f) return q.first;
            }
        }
        cells[{c[0], c[1], c[2]}].push_back({count, {p[0], p[1], p[2]}});
        return count++;
    }
};

struct Solid {
    double volume = 0.0;
    int openEdges = 0, triangles = 0;
};
// One piece's surface over all the parts, posed: its volume, and the edges with no partner (0: closed).
Solid SolidOf(const Loaded& b, uint32_t id, const float* rows) {
    Solid s;
    std::map<std::pair<int, int>, int> edges;
    Places places;
    for (size_t i = 0; i < b.parts.size(); ++i) {
        const uint32_t own = b.parts[i].Vertices();
        for (const auto& p : b.cuts[i].pieces) {
            if (p.id != id) continue;
            for (size_t t = 0; t + 2 < p.index.size(); t += 3) {
                float q[3][3];
                for (int k = 0; k < 3; ++k) {
                    const uint32_t v = p.index[t + static_cast<size_t>(k)];
                    if (v < own) Posed(rows, &b.parts[i].joint[size_t{4} * v], &b.parts[i].weight[size_t{4} * v], &b.parts[i].position[size_t{3} * v], q[k]);
                    else Posed(rows, b.cuts[i].added[v - own].joint, b.cuts[i].added[v - own].weight, b.cuts[i].added[v - own].position, q[k]);
                }
                ++s.triangles;
                s.volume += (static_cast<double>(q[0][0]) * (q[1][1] * q[2][2] - q[1][2] * q[2][1]) -
                             static_cast<double>(q[0][1]) * (q[1][0] * q[2][2] - q[1][2] * q[2][0]) +
                             static_cast<double>(q[0][2]) * (q[1][0] * q[2][1] - q[1][1] * q[2][0])) / 6.0;
                for (int k = 0; k < 3; ++k) {
                    const int a = places.Of(q[k]), c = places.Of(q[(k + 1) % 3]);
                    if (a == c) continue;
                    ++edges[{a, c}];
                    --edges[{c, a}];
                }
            }
        }
    }
    for (const auto& e : edges) s.openEdges += e.second > 0 ? e.second : 0;
    return s;
}

void TestLayout() {
    for (const float f : {0.0f, 1.0f, -1.0f, 0.333f, 12.75f, -300.5f, 1.0e-6f, 65000.0f}) {
        const float back = detail::Half(detail::ToHalf(f));
        Check("half: there and back", std::fabs(back - f) <= std::fabs(f) * 0.0006f + 1.0e-7f);
    }
    auto body = testbody::Make();
    RawMesh r;
    const char* why = nullptr;
    Check("plan: the game's commonest layout", PlanStreams(body[0].table, 7, 5, 7, &r, &why));
    Check("plan: five blocks, the place and its sign in one", r.blocks.size() == 5 && r.streams[1].block == 0 && r.streams[1].offset == 6);
    Check("plan: the tangent beside the normal", r.streams[3].block == 1 && r.streams[3].offset == 4);
    StreamEntry t[7];
    std::memcpy(t, body[0].table, sizeof(t));
    t[5].format = 1;
    Check("plan: unknown joints are refused", !PlanStreams(t, 7, 5, 7, &r, &why));
    std::memcpy(t, body[0].table, sizeof(t));
    t[3].count -= 1;
    Check("plan: two counts are refused", !PlanStreams(t, 7, 5, 7, &r, &why));
    Check("plan: no skin is refused", !PlanStreams(body[0].table, 7, 5, 5, &r, &why));
    Check("plan: an empty table is refused", !PlanStreams(body[0].table, 0, 0, 0, &r, &why));
}

void TestDecodeAndWhole() {
    Loaded b = LoadBody();
    Check("rebind: the coat's particles are bound", b.bound > 0 && b.lost == 0 && b.parts[2].simulated > 0);
    bool sums = true, known = true;
    for (const Decoded& d : b.parts) {
        for (uint32_t v = 0; v < d.Vertices(); ++v) {
            float s = 0.0f;
            for (int k = 0; k < 4; ++k) {
                s += d.weight[size_t{4} * v + k];
                known = known && d.joint[size_t{4} * v + k] < testbody::kJoints;
            }
            sums = sums && std::fabs(s - 1.0f) < 1.0e-4f;
        }
    }
    Check("rebind: every vertex's weights sum to one", sums);
    Check("rebind: only the skeleton's joints are left", known);

    // Not cut: one piece, one block of rows. Every vertex where the game would have it.
    RowTable rows;
    Check("rows: one piece", rows.Add(0, JointsOf(0, b.parts, b.cuts)));
    std::vector<float> pose;
    const float still[3] = {5, -3, 1};
    testbody::Pose(0.8f, still, &pose);
    std::vector<float> now(static_cast<size_t>(rows.end()) * kRowFloats, 0.0f);
    const PoseFn his = [](void*, uint32_t, const uint16_t* j, int n, const float* h, int, float* out) {
        for (int k = 0; k < n; ++k) std::memcpy(out + k * kRowFloats, h + j[k] * kRowFloats, kRowBytes);
        return true;
    };
    Check("rows: filled from his own", FillRows(rows, his, nullptr, pose.data(), testbody::kJoints, now.data()) == 0);
    for (size_t i = 0; i < 2; ++i) {
        Packed p;
        const char* why = nullptr;
        Check("pack: whole", Pack(b.raw[i], b.parts[i], b.cuts[i], rows, &p, &why) && p.added == 0 && p.clamped == 0);
        Check("pack: as many vertices and indices as it had", p.vertices == b.raw[i].vertices && p.index.size() == b.raw[i].index.size());
        float worst = 0.0f;
        for (size_t k = 0; k < p.index.size(); ++k) {
            float a[3], c[3];
            const uint32_t v = b.raw[i].index[k];
            ShaderPlace(b.raw[i], p, p.index[k], now.data(), a);
            Posed(pose.data(), &b.parts[i].joint[size_t{4} * v], &b.parts[i].weight[size_t{4} * v], &b.parts[i].position[size_t{3} * v], c);
            for (int x = 0; x < 3; ++x) worst = std::fmax(worst, std::fabs(a[x] - c[x]));
        }
        Check("pack: every vertex where his own palette puts it", worst < 0.02f);
        // Its other bytes are the source's own.
        bool same = true;
        std::vector<uint8_t> seen(p.vertices, 0);
        for (size_t k = 0; k < p.index.size(); ++k) {
            const uint32_t to = p.index[k], from = b.raw[i].index[k];
            if (seen[to]) continue;
            seen[to] = 1;
            for (size_t blk = 0; blk < 3; ++blk) {
                const uint32_t st = p.blocks[blk].stride;
                same = same && std::memcmp(&p.blocks[blk].bytes[static_cast<size_t>(to) * st], &b.raw[i].blocks[blk].bytes[static_cast<size_t>(from) * st], st) == 0;
            }
        }
        Check("pack: places, normals and UVs byte for byte", same);
    }
}

void TestCuts() {
    Loaded b = LoadBody();
    std::vector<float> pose;
    const float still[3] = {0, 0, 0};
    testbody::Pose(0.0f, still, &pose);
    const Solid whole = SolidOf(b, 0, pose.data());
    Check("body: closed", whole.openEdges == 0 && whole.volume > 1000.0);
    RowTable rows;
    rows.Add(0, JointsOf(0, b.parts, b.cuts));
    std::vector<uint32_t> living = {0};
    std::map<uint32_t, uint32_t> parent;
    uint32_t next = 1;
    double cutMs = 0.0, packMs = 0.0;
    std::vector<Packed> packed(b.parts.size());
    for (int c = 0; c < 6; ++c) {
        // Each cut goes through every piece it crosses, in a new pose: as strokes through a body that lies.
        testbody::Pose(0.25f * static_cast<float>(c), still, &pose);
        const std::vector<uint32_t> before = living;
        const RowTable old = rows;
        for (const uint32_t id : before) {
            const double t = Now();
            const HalveReport r = Halve(b.parts, &b.cuts, id, next, next + 1, testbody::kCuts[c].point, testbody::kCuts[c].normal, pose.data(), true);
            cutMs += Now() - t;
            if (!r.cut()) continue;
            Check("cut: every line is closed and filled", r.open == 0 && r.loops > 0 && r.capTriangles > 0);
            living.erase(std::find(living.begin(), living.end(), id));
            living.push_back(next);
            living.push_back(next + 1);
            parent[next] = parent[next + 1] = id;
            next += 2;
        }
        rows.Keep(living);
        for (const uint32_t id : living) {
            if (!rows.Find(id)) Check("rows: a new piece fits", rows.Add(id, JointsOf(id, b.parts, b.cuts)));
        }
        for (const auto& k : old.blocks()) {
            const RowTable::Blk* n = rows.Find(k.piece);
            Check("rows: a piece that lives on keeps its rows", !n || n->base == k.base);
        }
        const double t = Now();
        for (size_t i = 0; i < b.parts.size(); ++i) {
            const char* why = "";
            const bool ok = Pack(b.raw[i], b.parts[i], b.cuts[i], rows, &packed[i], &why);
            if (!ok) std::printf("  %s\n", why);
            Check("pack: after a cut", ok && packed[i].clamped == 0);
        }
        packMs += Now() - t;
    }
    std::printf("  six cuts: %zu pieces, %d rows; the cuts %.2f ms, the packing %.2f ms in all (%u triangles)\n", living.size(), rows.end(),
                cutMs, packMs, static_cast<unsigned>((packed[0].index.size() + packed[1].index.size() + packed[2].index.size()) / 3));
    Check("cuts: more than seven pieces", living.size() >= 7);
    testbody::Pose(0.0f, still, &pose);
    double sum = 0.0;
    int open = 0;
    for (const uint32_t id : living) {
        const Solid s = SolidOf(b, id, pose.data());
        sum += s.volume;
        open += s.openEdges;
        Check("cuts: every piece has a volume", s.volume > 0.0);
    }
    // The coat hangs on the skeleton's joints now, so its volume is the same body's: the sum is the whole's.
    Check("cuts: the pieces' volumes add up to the body's", std::fabs(sum - whole.volume) < whole.volume * 0.01);
    if (open) std::printf("  open edges %d\n", open);
    Check("cuts: every piece is closed (its caps meet its skin)", open == 0);

    // The pieces apart: each vertex goes with its own piece, to a hundredth of a centimetre.
    std::vector<float> now(static_cast<size_t>(rows.end()) * kRowFloats, 0.0f);
    const PoseFn apart = [](void*, uint32_t piece, const uint16_t* j, int n, const float* h, int, float* out) {
        for (int k = 0; k < n; ++k) {
            std::memcpy(out + k * kRowFloats, h + j[k] * kRowFloats, kRowBytes);
            out[k * kRowFloats + 3] += 1000.0f * static_cast<float>(piece);
        }
        return true;
    };
    FillRows(rows, apart, nullptr, pose.data(), testbody::kJoints, now.data());
    bool with = true;
    for (size_t i = 0; i < b.parts.size(); ++i) {
        size_t at = 0;
        for (const auto& p : b.cuts[i].pieces) {
            for (size_t k = 0; k < p.index.size(); ++k, ++at) {
                float q[3];
                ShaderPlace(b.raw[i], packed[i], packed[i].index[at], now.data(), q);
                with = with && std::fabs(q[0] - 1000.0f * static_cast<float>(p.id)) < 100.0f;
            }
        }
    }
    Check("apart: no vertex is left with another piece (nothing stretches)", with);

    // The frame of a cut: a new piece's last place is its parent's.
    RowTable a, z;
    a.Add(0, {1, 4, 7});
    a.Add(5, {2});
    z = a;
    z.Keep({5});
    z.Add(8, {4, 7});
    z.Add(9, {1, 4});
    std::vector<float> old(48, 0.0f), carried(static_cast<size_t>(z.end()) * kRowFloats, 0.0f);
    for (size_t k = 0; k < 4; ++k) old[k * kRowFloats] = static_cast<float>(k + 1);
    CarryRows(a, old.data(), z, [](uint32_t p) { return p == 9 ? 8u : 0u; }, carried.data());
    const auto first = [&](uint32_t piece, uint16_t joint) { return carried[static_cast<size_t>(RowTable::Row(*z.Find(piece), joint)) * kRowFloats]; };
    Check("carry: a child has its parent's rows, a grandchild too", first(8, 4) == 2.0f && first(8, 7) == 3.0f && first(9, 1) == 1.0f && first(5, 2) == 4.0f);
    RowTable small(4);
    Check("rows: a full palette refuses", small.Add(1, {1, 2, 3}) && !small.Add(2, {1, 2}) && small.end() == 3);
    RowTable holes(8);
    holes.Add(1, {1, 2, 3});
    holes.Add(2, {1, 2});
    holes.Add(3, {4, 5, 6});
    holes.Keep({1, 3});
    Check("rows: a new piece takes the rows of one that left", holes.Add(4, {7, 8}) && holes.Find(4)->base == 3 && holes.Find(3)->base == 5 && holes.end() == 8);
    Check("rows: never another's", !holes.Add(5, {1}));
    holes.Keep({3, 4});
    Check("rows: the first room", holes.Add(5, {1, 2, 3}) && holes.Find(5)->base == 0);
}

void TestRules(const char* exe) {
    uint8_t mesh[kMeshSize] = {};
    const auto put = [&](uintptr_t at, auto v) { std::memcpy(mesh + at, &v, sizeof(v)); };
    auto body = testbody::Make();
    put(kMeshTriangles, 0xAB000000u | static_cast<uint32_t>(body[0].index.size() / 3));
    put(kMeshFlags, 0x8001u);
    put(kMeshScale, 110.0f);
    put(kMeshIndices, reinterpret_cast<uint64_t>(body[0].index.data()));
    put(kMeshTable, reinterpret_cast<uint64_t>(body[0].table));
    put(kMeshStreams, 7u);
    put(kMeshIndexCount, static_cast<uint32_t>(body[0].index.size()));
    mesh[kMeshInputs] = 5;
    mesh[kMeshSkinFirst] = 5;
    mesh[kMeshSkinEnd] = 7;
    std::memset(mesh + kMeshIndexHolder, 0xCC, 0x20);  // the game's own index buffer's holder
    const MeshFacts f = ReadFacts(mesh);
    Check("facts: a mesh that can be cut", WhyNot(f) == nullptr && f.streams == 7 && f.indices == body[0].index.size());
    MeshFacts g = f;
    g.triangles = 0;
    Check("facts: not streamed in", WhyNot(g) && std::string(WhyNot(g)) == "not streamed in");
    g = f;
    g.skinEnd = 5;
    Check("facts: a rigid mesh", WhyNot(g) != nullptr);
    g = f;
    g.indexData = 0;
    Check("facts: no indices in memory", WhyNot(g) != nullptr);
    Packed p;
    p.streams = {{kPos16, 0, 0}, {kJoints16, 1, 0}, {kBytes4, 2, 0}};
    p.blocks = {{8, 0, std::vector<uint8_t>(24)}, {8, 0, std::vector<uint8_t>(24)}, {4, 0, std::vector<uint8_t>(12)}};
    p.vertices = 3;
    p.index = {0, 1, 2};
    StreamEntry table[kMostStreams];
    tsv::decap::Holder holders[kMostStreams], none;
    uint8_t empty[0x20];
    std::memcpy(empty, &none, sizeof(empty));
    FillTable(p, table);
    MakeOurs(mesh, p, table, holders, empty);
    Check("ours: the game's index buffer is NOT in our copy (the maker would let it go)", std::memcmp(mesh + kMeshIndexHolder, empty, 0x20) == 0);
    const MeshFacts o = ReadFacts(mesh);
    uint64_t at = 0;
    std::memcpy(&at, mesh + kMeshHolders, 8);
    Check("ours: our streams, holders and counts", o.table == reinterpret_cast<uint64_t>(table) && at == reinterpret_cast<uint64_t>(holders) &&
                                                       o.indices == 3 && o.triangles == 1 && o.indexData == reinterpret_cast<uint64_t>(p.index.data()));
    Check("ours: its three streams, the joints after the one input", o.streams == 3 && o.inputs == 1 && o.skinFirst == 1 && o.skinEnd == 3 && mesh[0x9D] == 1 &&
                                                                         mesh[kMeshLastEnd] == 3);
    WholeBox(mesh);
    float box[6];
    std::memcpy(box, mesh + kMeshBox, sizeof(box));
    Check("ours: the gore's box is all of it", box[0] == -1.0f && box[5] == 1.0f && ReadFacts(mesh).scale == 110.0f);
    // A face's skin: two streams between the inputs and the joints, four after the weights, of other lengths.
    StreamEntry face[kMostStreams];
    std::memcpy(face, body[0].table, 7 * sizeof(StreamEntry));
    face[7] = face[5];
    face[8] = face[6];
    face[5] = {face[5].data, 107531, 8, body[0].count, 0};
    face[6] = {face[6].data, 9220, 4, body[0].count * 4 + 7, 0};
    for (int k = 9; k < 13; ++k) face[k] = {face[0].data, 107525, 4, 55, 0};
    MeshFacts skin = f;
    skin.streams = 13;
    skin.skinFirst = 7;
    skin.skinEnd = 9;
    Check("facts: a face's skin can be cut", WhyNot(skin) == nullptr);
    const int count = OurStreams(face, skin);
    RawMesh raw;
    const char* why = "";
    Check("facts: of it the inputs, the joints and the weights are taken", count == 7 && std::memcmp(face, body[0].table, 7 * sizeof(StreamEntry)) == 0 &&
                                                                              PlanStreams(face, count, count - 2, count, &raw, &why) && raw.vertices == body[0].count);
    skin.skinEnd = 8;
    Check("facts: joints with no weights are refused", WhyNot(skin) != nullptr);
    uint32_t flags = 0;
    std::memcpy(&flags, mesh + kMeshFlags, 4);
    Check("ours: marked as streamed in", flags == 1u && mesh[kMeshTriangles + 3] == 0xAB);

    using tsv::slice::ParseConfig;
    auto c = ParseConfig("halves");
    Check("slice.txt: halves", c.halves && c.pieces == 2 && c.mode == tsv::slice::Mode::Off && !c.unknown);
    c = ParseConfig("halves 7 apart 15 height 95 cap off");
    Check("slice.txt: halves with its words", c.pieces == 7 && c.apart == 15.0f && c.height == 95.0f && c.heightSet && !c.caps && !c.unknown);
    c = ParseConfig("halves 40");
    Check("slice.txt: at most eight", c.pieces == 8);
    Check("slice.txt: no word is still the old probe", !ParseConfig("").halves && ParseConfig("").mode == tsv::slice::Mode::Probe);

    if (!exe) return;
    std::ifstream in(exe, std::ios::binary);
    std::vector<uint8_t> file((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (file.size() < 0x1000) {
        std::printf("  (no exe at %s)\n", exe);
        return;
    }
    const auto u32 = [&](size_t o) { return detail::Get<uint32_t>(&file[o]); };
    const auto u16 = [&](size_t o) { return detail::Get<uint16_t>(&file[o]); };
    const size_t pe = u32(0x3C), sections = pe + 24 + u16(pe + 20);
    const auto fetch = [&](uint32_t rva, size_t n) -> const uint8_t* {
        for (int k = 0; k < u16(pe + 6); ++k) {
            const size_t s = sections + size_t{40} * k;
            if (rva >= u32(s + 12) && rva + n <= u32(s + 12) + u32(s + 16)) return &file[u32(s + 20) + rva - u32(s + 12)];
        }
        return nullptr;
    };
    Check("exe: the maker's bytes", tsv::decap::PatternAt(fetch(kMakerRva, 64), kMakerPattern));
    Check("exe: the let-go is the call in it", tsv::decap::CallTarget(fetch, kMakerRva + kLetGoAt, kLetGoCall) == 0x7E23A0);
}

// Real meshes, when there is a dump of them (made by hand from the player's own copy, never in the repository): u32
// joints, u32 parts; a part: u32 class, 4 f32 (offset, scale), u32 vertices, indices, streams, first skin stream, {u32
// format, stride, place} a stream, u64 bytes, the streams' bytes, the indices.
void TestDump(const char* path) {
    std::ifstream in(path, std::ios::binary);
    std::vector<uint8_t> file((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (file.size() < 8) return;
    size_t at = 0;
    const auto u32 = [&] {
        const uint32_t v = detail::Get<uint32_t>(&file[at]);
        at += 4;
        return v;
    };
    const int joints = static_cast<int>(u32());
    const uint32_t count = u32();
    Loaded b;
    size_t vertices = 0, triangles = 0;
    int refused = 0, simulated = 0, bad = 0;
    double decode = 0.0;
    for (uint32_t i = 0; i < count; ++i) {
        RawMesh r;
        at += 4;
        float place[4];
        std::memcpy(place, &file[at], 16);
        at += 16;
        const uint32_t n = u32(), indices = u32(), streams = u32(), first = u32();
        StreamEntry t[kMostStreams];
        for (uint32_t s = 0; s < streams; ++s) {
            t[s].format = u32();
            t[s].stride = u32();
            t[s].data = u32();
            t[s].count = n;
        }
        const uint64_t bytes = detail::Get<uint64_t>(&file[at]);
        at += 8;
        for (uint32_t s = 0; s < streams; ++s) t[s].data += reinterpret_cast<uint64_t>(&file[at]);
        const char* why = nullptr;
        if (!PlanStreams(t, static_cast<int>(streams), static_cast<int>(first), static_cast<int>(streams), &r, &why)) {
            std::printf("  a part is refused: %s\n", why);
            ++refused;
        } else {
            const double t0 = Now();
            std::memcpy(r.offset, place, 12);
            r.scale = place[3];
            for (Block& k : r.blocks) {
                const auto* from = reinterpret_cast<const uint8_t*>(static_cast<uintptr_t>(k.data));
                k.bytes.assign(from, from + static_cast<size_t>(n) * k.stride);
            }
            r.index.resize(indices);
            std::memcpy(r.index.data(), &file[at + bytes], size_t{2} * indices);
            Decoded d;
            Decode(r, joints, &d);
            decode += Now() - t0;
            simulated += d.simulated;
            bad += d.bad;
            vertices += n;
            triangles += indices / 3;
            b.cuts.push_back(Whole(r, 0));
            b.raw.push_back(std::move(r));
            b.parts.push_back(std::move(d));
        }
        at += bytes + size_t{2} * indices;
    }
    const double t0 = Now();
    b.bound = Rebind(&b.parts, &b.lost);
    const double t1 = Now();
    std::printf("  dump: %zu parts (%d refused), %zu vertices, %zu triangles; %d simulated vertices, %d particles bound, %d lost, %d bad "
                "joints; decoded in %.1f ms, bound in %.1f ms\n",
                b.parts.size(), refused, vertices, triangles, simulated, b.bound, b.lost, bad, decode, t1 - t0);
    Check("dump: every part can be cut", refused == 0 && b.lost == 0 && bad == 0);
    std::vector<float> pose(static_cast<size_t>(joints) * kRowFloats, 0.0f);
    for (int j = 0; j < joints; ++j) {
        float* r = &pose[static_cast<size_t>(j) * kRowFloats];
        r[0] = r[5] = r[10] = 1.0f;
    }
    RowTable rows;
    rows.Add(0, JointsOf(0, b.parts, b.cuts));
    std::vector<uint32_t> living = {0};
    uint32_t next = 1;
    const TestCutList strokes = {{{0, 0, 105}, {0, 0.3f, 0.954f}}, {{0, 0, 130}, {0, -0.6f, 0.8f}}, {{0, 0, 60}, {0.1f, 0, 0.995f}},
                                 {{0, 40, 140}, {0, 1, 0}},        {{0, 0, 90}, {0.5f, 0.2f, 0.8426f}}, {{0, 0, 145}, {0, 0, 1}}};
    for (const auto& stroke : strokes) {
        const auto before = living;
        double cut = 0.0;
        int split = 0, loops = 0, open = 0;
        for (const uint32_t id : before) {
            const double t = Now();
            const HalveReport r = Halve(b.parts, &b.cuts, id, next, next + 1, stroke.first.data(), stroke.second.data(), pose.data(), true);
            cut += Now() - t;
            if (!r.cut()) continue;
            split += r.split;
            loops += r.loops;
            open += r.open;
            living.erase(std::find(living.begin(), living.end(), id));
            living.push_back(next);
            living.push_back(next + 1);
            next += 2;
        }
        const double t = Now();
        rows.Keep(living);
        for (const uint32_t id : living) {
            if (!rows.Find(id)) rows.Add(id, JointsOf(id, b.parts, b.cuts));
        }
        size_t bytes = 0;
        int clamped = 0;
        uint32_t added = 0;
        bool ok = true;
        for (size_t i = 0; i < b.parts.size(); ++i) {
            Packed p;
            const char* why = "";
            if (!Pack(b.raw[i], b.parts[i], b.cuts[i], rows, &p, &why)) {
                std::printf("  not packed: %s\n", why);
                ok = false;
            }
            bytes += p.Bytes();
            clamped += p.clamped;
            added += p.added;
        }
        Check("dump: packed", ok);
        std::printf("  dump: %zu pieces: cut %.1f ms (%d triangles split, %d lines filled, %d open), packed %.1f ms (%.1f MB, %u more vertices, %d "
                    "put back in their box), %d rows (%.0f KB a frame)\n",
                    living.size(), cut, split, loops, open, Now() - t, static_cast<double>(bytes) / 1048576.0, added, clamped, rows.end(),
                    rows.end() * 48.0 / 1024.0);
    }
    std::vector<float> now(static_cast<size_t>(rows.end()) * kRowFloats), out = now;
    const PoseFn his = [](void*, uint32_t, const uint16_t* j, int n, const float* h, int, float* o) {
        for (int k = 0; k < n; ++k) std::memcpy(o + k * kRowFloats, h + j[k] * kRowFloats, kRowBytes);
        return true;
    };
    const float cam[3] = {1, 2, 3};
    const double t = Now();
    for (int k = 0; k < 200; ++k) {
        FillRows(rows, his, nullptr, pose.data(), joints, now.data());
        Relative(now.data(), rows.end(), cam, out.data());
    }
    std::printf("  dump: a frame's rows take %.3f ms\n", (Now() - t) / 200.0);
}

}  // namespace

int main(int argc, char** argv) {
    TestLayout();
    TestDecodeAndWhole();
    TestCuts();
    TestRules(argc > 1 ? argv[1] : nullptr);
    if (argc > 2) TestDump(argv[2]);
    std::printf("slice_pieces_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
