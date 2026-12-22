#pragma once

// mesh_cut_selftest --install: the samurai's own meshes, from the player's install (read only), as HeroBody.h reads
// them for the fallen samurai, kept as skinned meshes and cut. Nothing read here is written anywhere but the
// pictures --dump asks for.

#include "game/ClassBank.h"
#include "game/FallenRagdoll.h"
#include "game/HeroBody.h"
#include "game/HeroBodyIndex.h"
#include "game/ItemModelLoad.h"

namespace install {

namespace hb = tsv::herobody;
namespace im = tsv::itemmodel;
namespace ix = hb::index;

// Whole outfits: what the slicing has to bear.
struct Outfit {
    const char* name;
    std::vector<const char*> meshes;
};
inline std::vector<Outfit> Looks() {
    return {
        {"broken armour", {"hero_head", "hero_hair_beard", "hero_hair_sakai_rank1", "hero_body_hands", "hero_samurai_armor_broken",
                           "hero_samurai_armor_broken_rank_1_shirt", "hero_samurai_armor_broken_shoulder_anim",
                           "hero_samurai_armor_footwear_all_ranks", "hero_body_l_lower_arm", "hero_body_r_lower_arm"}},
        {"bare", {"hero_head", "hero_hair_beard", "hero_hair_sakai_rank1", "hero_body_hands", "hero_body_l_lower_arm", "hero_body_r_lower_arm",
                  "hero_body_l_upper_arm", "hero_body_r_upper_arm", "hero_body_torso", "hero_body_legs", "hero_body_feet"}},
        {"cloth", {"hero_head", "hero_hair_beard", "hero_hair_sakai_rank1", "hero_body_hands", "hero_injured_upper_body", "hero_injured_pants",
                   "hero_injured_footwear", "hero_body_l_lower_arm", "hero_body_r_lower_arm"}},
        {"great armour", {"hero_head", "hero_hair_beard", "hero_body_hands", "hero_kamakura_armor_all_ranks", "hero_kamakura_armor_rank2_3",
                          "hero_kamakura_armor_rank3", "hero_kamakura_armor_jacket_rank2", "hero_body_l_lower_arm", "hero_body_r_lower_arm"}},
        {"leather and mail", {"hero_head", "hero_hair_beard", "hero_body_hands", "hero_ghost_armor_shared_all", "hero_ghost_armor_shared_rank2_3",
                              "hero_ghost_armor_rank3", "hero_body_l_lower_arm", "hero_body_r_lower_arm"}},
    };
}

// One mesh of the finest class within `most` triangles, in metres. The cloth's own joints follow the skeleton's
// joint nearest their middle, as HeroBody.h SkinMesh does it.
inline bool ReadMesh(const std::vector<uint8_t>& x, const hb::Package& pkg, const std::vector<hb::M4>& rest, int most, Made* out, const char** why) {
    uint64_t buffers = 0;
    std::vector<im::Sub> subs;
    if (!im::ParseXmesh(x.data(), x.size(), &buffers, &subs, why)) return false;
    std::vector<im::ClassTris> sizes;
    for (const auto& s : subs) {
        auto it = pkg.records.find(s.hash);
        if (it != pkg.records.end()) sizes.push_back({s.Class(), static_cast<int>(it->second.indices / 3)});
    }
    const int cls = im::ChooseClass(sizes, most);
    if (cls < 0) return (*why = "no record", false);
    const auto nearest = [&](V3 at, const std::vector<int>& among) {
        int best = 0;
        double bestD = 1e30;
        const size_t n = among.empty() ? rest.size() : among.size();
        for (size_t k = 0; k < n; ++k) {
            const int j = among.empty() ? static_cast<int>(k) : among[k];
            const V3 m = V3{rest[j].m[0][3], rest[j].m[1][3], rest[j].m[2][3]} * 0.01f - at;
            const double d = Dot(m, m);
            if (d < bestD && (!among.empty() || rest[j].m[2][3] > 1.0f)) bestD = d, best = j;
        }
        return best;
    };
    uint32_t material = 0;
    for (const auto& s : subs) {
        auto it = pkg.records.find(s.hash);
        ++material;
        if (s.Class() != cls || it == pkg.records.end()) continue;
        const hb::Record& r = it->second;
        int pos = -1, nrm = -1, uv = -1, ids = -1, wts = -1;
        for (int k = 0; k < s.streams && k < static_cast<int>(r.attrs.size()); ++k) {
            const uint32_t f = r.attrs[k].format;
            if (pos < 0 && (f == im::kPosition16 || f == im::kPosition32)) pos = k;
            if (nrm < 0 && f == im::kNormal10) nrm = k;
            if (uv < 0 && f == im::kUvHalf) uv = k;
            if (f == hb::kBoneIds) ids = k;
            if (f == hb::kBoneWeights) wts = k;
        }
        if (pos < 0) continue;
        const uint32_t count = r.attrs[pos].count, base = static_cast<uint32_t>(out->p.size());
        for (const int k : {pos, nrm, uv, ids, wts}) {
            if (k >= 0 && (r.attrs[k].count != count || buffers + s.stream[k] + static_cast<uint64_t>(count) * r.attrs[k].stride > x.size() + 16)) return (*why = "a stream runs past", false);
        }
        const auto at = [&](int stream, uint32_t i) { return x.data() + buffers + s.stream[stream] + static_cast<uint64_t>(i) * r.attrs[stream].stride; };
        std::vector<int> uses;
        std::map<int, std::pair<V3, float>> cloth;
        std::vector<int16_t> raw(static_cast<size_t>(count) * 4, 0);
        for (uint32_t i = 0; i < count; ++i) {
            float p[3];
            for (int k = 0; k < 3; ++k) {
                if (r.attrs[pos].format == im::kPosition16) {
                    int16_t c;
                    std::memcpy(&c, at(pos, i) + 2 * k, 2);
                    p[k] = c / 32767.0f * r.scale + r.offset[k];
                } else {
                    std::memcpy(&p[k], at(pos, i) + 4 * k, 4);
                }
            }
            V3 n{0, 0, 1};
            if (nrm >= 0) {
                uint32_t w;
                std::memcpy(&w, at(nrm, i), 4);
                n = {(w & 1023u) / 511.5f - 1.0f, (w >> 10 & 1023u) / 511.5f - 1.0f, (w >> 20 & 1023u) / 511.5f - 1.0f};
                n = n * (1.0f / std::max(1e-4f, Len(n)));
            }
            uint16_t h[2] = {};
            if (uv >= 0) std::memcpy(h, at(uv, i), 4);
            const float u = im::detail::Half(h[0]), v = im::detail::Half(h[1]);
            const V3 q = V3{p[0], p[1], p[2]} * 0.01f;
            const uint32_t id = out->Add(q, n, std::isfinite(u) ? u : 0.0f, std::isfinite(v) ? v : 0.0f);
            if (ids < 0 || wts < 0) continue;
            uint8_t wb[4];
            std::memcpy(&raw[4 * i], at(ids, i), 8);
            std::memcpy(wb, at(wts, i), 4);
            const int16_t* j = &raw[4 * i];
            float w[4] = {0.0f, j[1] != -1 ? wb[0] / 255.0f : 0.0f, j[2] != -1 ? wb[1] / 255.0f : 0.0f, j[3] != -1 ? wb[2] / 255.0f : 0.0f};
            w[0] = std::max(0.0f, 1.0f - w[1] - w[2] - w[3]);
            for (int k = 0; k < 4; ++k) {
                out->w[4 * id + k] = w[k];
                out->j[4 * id + k] = j[k] >= 0 ? static_cast<uint16_t>(j[k]) : 0;
                if (!(w[k] > 0.0f)) continue;
                if (j[k] >= 0) {
                    if (std::find(uses.begin(), uses.end(), j[k]) == uses.end()) uses.push_back(j[k]);
                } else if (j[k] < -1) {
                    auto& c = cloth[j[k]];
                    c.first = c.first + q * w[k];
                    c.second += w[k];
                }
            }
        }
        if (!cloth.empty()) {
            std::map<int, int> to;
            V3 all{};
            float sum = 0.0f;
            for (const auto& c : cloth) all = all + c.second.first, sum += c.second.second;
            for (const auto& c : cloth) to[c.first] = uses.empty() ? nearest(all * (1.0f / sum), {}) : nearest(c.second.first * (1.0f / c.second.second), uses);
            for (uint32_t i = 0; i < count; ++i) {
                for (int k = 0; k < 4; ++k) {
                    auto t = to.find(raw[4 * i + k]);
                    if (t != to.end()) out->j[4 * (base + i) + k] = static_cast<uint16_t>(t->second);
                }
            }
        }
        for (uint32_t t = 0; t < r.indices; ++t) {
            uint16_t i;
            std::memcpy(&i, x.data() + buffers + s.indexOffset + 2ull * t, 2);
            if (i >= count) return (*why = "an index points past", false);
            out->index.push_back(base + i);
        }
        out->Sub(material);
    }
    return !out->index.empty();
}

inline std::vector<M34> Metres(const std::vector<hb::M4>& skin) {
    std::vector<M34> out(skin.size());
    for (size_t j = 0; j < skin.size(); ++j) {
        for (int i = 0; i < 3; ++i) {
            for (int k = 0; k < 4; ++k) out[j].m[i][k] = skin[j].m[i][k] * (k == 3 ? 0.01f : 1.0f);
        }
    }
    return out;
}

}  // namespace install

void InstallRun(const std::string& dir, const std::string& dump, int only, mc::Scratch* s) {
    using namespace install;
    im::Archives archives([dir](const std::string& name) -> tsv::classbank::FileRead {
        FILE* f = std::fopen((dir + "/cache_pc/psarc/" + name).c_str(), "rb");
        if (!f) return tsv::classbank::FileRead();
        return [f](uint64_t offset, void* dst, size_t n) {
            return _fseeki64(f, static_cast<long long>(offset), SEEK_SET) == 0 && std::fread(dst, 1, n, f) == n;
        };
    });
    const auto entry = [&](const char* archive, const uint8_t md5[16], uint32_t size, std::vector<uint8_t>* out, const char** why) {
        tsv::classbank::Dsar* d = archives.Get(archive, why);
        if (!d) return false;
        auto read = [d](uint64_t off, uint8_t* dst, size_t n) { return d->Read(off, dst, n); };
        tsv::classbank::Entry e;
        if (!tsv::classbank::FindEntry(read, md5, &e, why)) return false;
        if (e.size != size) return (*why = "size", false);
        out->resize(static_cast<size_t>(e.size));
        return d->Read(e.offset, out->data(), out->size());
    };
    std::vector<uint8_t> package;
    hb::Package pkg;
    const char* why = "";
    const bool read = entry(ix::kPackageArchive, ix::kPackageMd5, ix::kPackageSize, &package, &why) &&
                      hb::ParsePackage(package.data(), package.size(), nullptr, &pkg, &why);
    Check("install: the package read", read);
    if (!read) return (void)std::printf("install: not read: %s\n", why);
    const std::vector<hb::M4> rest = hb::RestPose(pkg.joints), dead = hb::DeadPose(pkg.joints, rest);
    // Two poses: standing with the arms down, and the ragdoll settled on flat ground.
    std::vector<hb::M4> skin(rest.size());
    for (size_t j = 0; j < rest.size(); ++j) skin[j] = hb::Mul(dead[j], hb::Inverse(rest[j]));
    const std::vector<M34> stand = Metres(skin);
    namespace fr = tsv::fallen;
    fr::Field f = fr::GameGrid();
    for (int k = 0; k < f.nx * f.ny; ++k) f.h[k] = 0.0f, f.has[k] = 1;
    int answered = 0;
    fr::Complete(&f, 0.0f, &answered, &why);
    fr::Result lying;
    const bool settled = fr::Settle(pkg.joints, rest, dead, f, 7, &lying);
    Check("install: the ragdoll settled", settled);
    const std::vector<M34> lie = settled ? Metres(lying.skin) : stand;
    struct Stroke {
        const char* name;
        V3 at, n;
        bool lying;
    };
    const Stroke strokes[10] = {{"the waist", {0, 0, 1.08f}, {0.1f, 0.2f, 1}, false},
                                {"the chest, shoulder to hip", {0, 0, 1.25f}, {0.2f, 0.9f, 1}, false},
                                {"the neck", {0, 0, 1.53f}, {0.2f, 0.1f, 1}, false},
                                {"both thighs", {0, 0, 0.68f}, {0.1f, 0.2f, 1}, false},
                                {"the left upper arm", {0, 0.25f, 1.22f}, {0, -0.3f, 1}, false},
                                {"lengthwise", {0.0f, 0.02f, 1.0f}, {0.05f, 1, 0.1f}, false},
                                {"the shins", {0, 0, 0.30f}, {-0.3f, 0, 1}, false},
                                {"lying, across the middle", {}, {1, 0.2f, 0.1f}, true},
                                {"lying, a slant", {}, {0.6f, 1, 0.3f}, true},
                                {"lying, level with the ground", {}, {0.05f, 0.03f, 1}, true}};
    mc::Options o;
    o.core = g_core;
    const std::vector<Outfit> looks = Looks();
    for (size_t L = 0; L < looks.size(); ++L) {
        if (only >= 0 && static_cast<int>(L) != only) continue;
        std::vector<Made> meshes;
        for (const char* name : looks[L].meshes) {
            const ix::File* file = nullptr;
            for (int i = 0; i < ix::kMeshCount; ++i) {
                if (std::string(ix::kMeshes[i].name) == name) file = &ix::kMeshes[i];
            }
            std::vector<uint8_t> x;
            Made m;
            const char* w = "not indexed";
            const bool ok = file && entry("gapack_meshes.psarc", file->md5, file->size, &x, &w) && ReadMesh(x, pkg, rest, 25000, &m, &w);
            if (!ok) std::printf("  %s: %s\n", name, w);
            if (ok) meshes.push_back(std::move(m));
        }
        std::vector<const Made*> all;
        for (const Made& m : meshes) all.push_back(&m);
        if (all.empty()) continue;
        double t = OwnMs();
        const mc::Body whole = BodyOf(all, static_cast<uint32_t>(rest.size()), s);
        const double build = (OwnMs() - t);
        if (whole.pieces.empty()) continue;
        std::printf("\n%s: %zu meshes, %u triangles, %d shells, %d without a surface; %.1f ms to build; volume %.1f l%s\n", looks[L].name, all.size(), whole.Triangles(),
                    whole.shells, whole.degenerate, build, whole.pieces[0].volume * 1000.0f, whole.pieces[0].exact ? "" : " (estimated)");
        int area = 0, areaCapped = 0;
        for (int k = 0; k < 10; ++k) {
            const Stroke& st = strokes[k];
            const std::vector<M34>& pal = st.lying ? lie : stand;
            mc::Body b = whole;
            V3 at = st.at;
            if (st.lying) {
                V3 lo{1e9f, 1e9f, 1e9f}, hi = lo * -1.0f;
                for (uint32_t v = 0; v < b.meshes[4].Vertices(); v += 5) {
                    const V3 p = mc::Pose(b.meshes[4], v, pal.data());
                    lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
                    hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
                }
                at = (lo + hi) * 0.5f;
            }
            mc::CutReport r;
            t = OwnMs();
            const mc::Status status = mc::Cut(&b, 0, {at, st.n}, pal.data(), static_cast<uint32_t>(pal.size()), o, s, &r);
            const double ms = (OwnMs() - t);
            int fates[mc::kFates] = {};
            double open = 0.0, closed = 0.0;
            for (const auto& l : r.loops) {
                ++fates[static_cast<int>(l.fate)];
                (l.fate == mc::Fate::LeftOpen || l.fate == mc::Fate::InsideOut || l.fate == mc::Fate::Failed ? open : closed) += l.length;
            }
            std::printf("  %-30s %s %5.1f ms; %zu + %zu pieces, %d merged, %d dropped (%.0f cm2); caps %.0f cm2, %u triangles;", st.name, mc::StatusName(status), ms,
                        r.above.size(), r.below.size(), r.merged, r.dropped, r.droppedArea * 1e4, r.capArea * 1e4, r.capTriangles);
            for (int q = 0; q < mc::kFates; ++q) {
                if (fates[q]) std::printf(" %d %s,", fates[q], mc::FateName(static_cast<mc::Fate>(q)));
            }
            std::printf(" %.0f%% of the line's length closed; joint alone %d\n", 100.0 * closed / std::max(1e-9, closed + open), r.rigid);
            Check("install: cut", status == mc::Status::Cut);
            Check("install: nothing failed to fill", fates[static_cast<int>(mc::Fate::Failed)] == 0);
            ++area;
            areaCapped += r.capArea > 0.0f;
            if (only >= 0) {
                std::vector<mc::LoopReport> loops = r.loops;
                std::sort(loops.begin(), loops.end(), [](const auto& a, const auto& c) { return a.length > c.length; });
                for (size_t q = 0; q < loops.size() && q < 14; ++q) {
                    const auto& l = loops[q];
                    std::printf("      %-17s %5.1f cm, %8.1f cm2, gap %5.1f cm, %3d edges, mesh %u (%s) sub %u\n", mc::FateName(l.fate), l.length * 100, l.area * 1e4, l.gap * 100, l.edges,
                                l.mesh, looks[L].meshes[std::min<size_t>(l.mesh, looks[L].meshes.size() - 1)], l.material);
                }
                for (const auto* side : {&r.above, &r.below}) {
                    for (uint32_t id : *side) {
                        const mc::Piece* p = b.Find(id);
                        std::printf("      piece %u: %zu triangles, %.2f l%s, %.0f x %.0f x %.0f cm, joint %d %.0f%%\n", id, p->index.size() / 3, p->volume * 1000, p->exact ? "" : "~",
                                    (p->hi.x - p->lo.x) * 100, (p->hi.y - p->lo.y) * 100, (p->hi.z - p->lo.z) * 100, p->joints.empty() ? -1 : p->joints[0].joint,
                                    p->joints.empty() ? 0.0f : p->joints[0].share * 100);
                    }
                }
            }
            if (!dump.empty() && status == mc::Status::Cut) {
                const float nl = Len(st.n);
                std::vector<picture::Tri> tris;
                int number = 0;
                for (const auto* side : {&r.above, &r.below}) {
                    for (uint32_t id : *side) {
                        const mc::Piece* p = b.Find(id);
                        const V3 push = st.n * ((side == &r.above ? 0.16f : -0.16f) / nl);
                        const int hue = number++;
                        AddPiece(b, *p, pal.data(), push, [&](const mc::Range& q, uint8_t c[3]) {
                            static constexpr uint8_t kTint[6][3] = {{150, 160, 176}, {176, 160, 130}, {120, 170, 130}, {190, 130, 170}, {120, 170, 190}, {200, 190, 100}};
                            for (int e = 0; e < 3; ++e) c[e] = static_cast<uint8_t>(kTint[hue % 6][e] * (0.75f + 0.25f * ((q.mesh * 7 + q.submesh * 3) % 5) / 4.0f));
                        }, &tris);
                    }
                }
                char path[600];
                std::snprintf(path, sizeof(path), "%s_%zu_%d.bmp", dump.c_str(), L, k);
                picture::Write(path, tris, 700, 800, st.lying ? 20.0f : 60.0f, st.lying ? 50.0f : -14.0f + 28.0f * (st.n.z > 0));
            }
        }
        std::printf("  %d of %d strokes left a closed face\n", areaCapped, area);
        // Ten strokes in a row on one body: each through its largest piece, in one pose or the other.
        mc::Body b = whole;
        Rng rng(3);
        double total = 0.0;
        int done = 0;
        for (int k = 0; k < 10; ++k) {
            const mc::Piece* big = &b.pieces[0];
            for (const mc::Piece& p : b.pieces) big = p.volume > big->volume ? &p : big;
            const std::vector<M34>& pal = k % 2 ? lie : stand;
            V3 mid{};
            size_t n = 0;
            for (const mc::Range& r : big->ranges) {
                for (uint32_t i = 0; i < r.indexCount; i += 7) mid = mid + mc::Pose(b.meshes[r.mesh], big->index[r.firstIndex + i], pal.data()), ++n;
            }
            mc::CutReport r;
            t = OwnMs();
            done += mc::Cut(&b, big->id, {mid * (1.0f / n), rng.Dir()}, pal.data(), static_cast<uint32_t>(pal.size()), o, s, &r) == mc::Status::Cut;
            total += (OwnMs() - t);
        }
        std::printf("  ten in a row: %d cut, %zu pieces, %u triangles, %.1f ms a cut\n", done, b.pieces.size(), b.Triangles(), total / 10);
        std::printf("  memory: %.1f MB whole, %.1f MB after the ten; the scratch %.1f MB\n", static_cast<double>(mc::Held(whole)) / 1048576.0,
                    static_cast<double>(mc::Held(b)) / 1048576.0, static_cast<double>(s->Bytes()) / 1048576.0);
        Check("install: ten in a row", done == 10);
    }
}
