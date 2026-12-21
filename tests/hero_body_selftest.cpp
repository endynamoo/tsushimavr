// Offline checks for the dead samurai's own look (src/game/HeroBody.h, docs/SPIRIT-CREATOR.md stage C):
// the matrices, the rest pose of a small skeleton, the dead pose's turns, the laying down, a texture's
// header and mip chain, the index's tables; with --install <game dir>, the whole default look read from
// that install (read only) as the game side does: the package, the skeleton, every mesh skinned, every
// colour texture's header; the ragdoll (FallenRagdoll.h) settled on flat ground and a 15-degree slope, skinned
// and set on it (--dump <prefix>: each settled body's triangles into <prefix>_<ground>.bin, for a look; --seed:
// another body's seed).
//   build\bin\hero_body_selftest.exe [--install <game dir>] [--dump <prefix>] [--seed <n>]

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#include "game/ClassBank.h"
#include "game/FallenRagdoll.h"
#include "game/HeroBody.h"
#include "game/HeroBodyIndex.h"
#include "game/ItemModelLoad.h"
#include "render/MeshOcclusion.h"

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

namespace hb = tsv::herobody;
bool Near(float a, float b, float e = 0.001f) { return std::fabs(a - b) <= e; }

void TestMatrices() {
    const float axis[3] = {0, 0, 1}, at[3] = {10, 0, 0};
    const hb::M4 t = hb::TurnAbout(axis, 3.14159265f / 2, at);
    float p[3];
    const float q[3] = {20, 0, 0};
    hb::Apply(t, q, 1.0f, p);
    Check("matrices: a quarter turn about z through (10,0,0)", Near(p[0], 10.0f) && Near(p[1], 10.0f) && Near(p[2], 0.0f));
    const hb::M4 i = hb::Inverse(t);
    float back[3];
    hb::Apply(i, p, 1.0f, back);
    Check("matrices: the inverse undoes it", Near(back[0], 20.0f) && Near(back[1], 0.0f, 0.01f));
    const hb::M4 id = hb::Mul(t, i);
    Check("matrices: times its inverse is the identity", Near(id.m[0][0], 1.0f) && Near(id.m[0][3], 0.0f, 0.01f));
}

void TestPose() {
    // A root, an arm joint 10 cm left of it and a hand 20 cm further; the rest pose composes them.
    std::vector<hb::Joint> joints(3);
    joints[1].parent = 0;
    joints[1].pos[1] = 10.0f;
    joints[2].parent = 1;
    joints[2].pos[1] = 20.0f;
    const std::vector<hb::M4> rest = hb::RestPose(joints);
    Check("pose: the rest places compose", Near(rest[2].m[1][3], 30.0f));
    // Skinning by pose x rest's inverse: the rest pose leaves a vertex where it is.
    const hb::M4 skin = hb::Mul(rest[2], hb::Inverse(rest[2]));
    float v[3];
    const float p[3] = {1, 31, 2};
    hb::Apply(skin, p, 1.0f, v);
    Check("pose: the rest pose skins to itself", Near(v[1], 31.0f) && Near(v[2], 2.0f));
    // The laying: up (z) to away (y), forward (x) to up (z), left (y) to across (x): a rotation.
    float l[3];
    const float up[3] = {0, 0, 1}, fwd[3] = {1, 0, 0}, left[3] = {0, 1, 0};
    hb::Lay(up, l);
    Check("lay: his up lies away", Near(l[1], 1.0f));
    hb::Lay(fwd, l);
    Check("lay: his face to the sky", Near(l[2], 1.0f));
    hb::Lay(left, l);
    Check("lay: his left across", Near(l[0], 1.0f));
    Check("pose: the turns name Jin's joints", hb::kDeadTurns[0].joint == 499 && hb::kDeadTurns[1].joint == 546);
}

void TestTexture() {
    uint8_t head[160] = {};
    std::memcpy(head, "XTBS", 4);
    const uint32_t start = 108, nameLength = 27;
    std::memcpy(head + 24, &start, 4);
    std::memcpy(head + 32, &nameLength, 4);
    const uint32_t bc1 = 251725312;
    const uint16_t w = 1024, h = 512;
    std::memcpy(head + 36 + nameLength + 20, &bc1, 4);
    std::memcpy(head + 36 + nameLength + 24, &w, 2);
    std::memcpy(head + 36 + nameLength + 26, &h, 2);
    uint64_t chain = 0;
    for (uint32_t l = 0; l < 11; ++l) chain += hb::LevelBytes(w, h, l, 8);
    hb::Texture t;
    const char* why = "";
    Check("texture: a BC1 with its whole chain", hb::ParseTexture(head, sizeof(head), start + chain, &t, &why) &&
                                                     t.dxgi == 71 && t.blockBytes == 8 && t.width == 1024 &&
                                                     t.height == 512 && t.levels == 11 && t.bytes == chain);
    Check("texture: a chain cut short keeps the whole levels",
          hb::ParseTexture(head, sizeof(head), start + hb::LevelBytes(w, h, 0, 8) + 10, &t, &why) && t.levels == 1);
    head[0] = 'Y';
    Check("texture: not an XTBS refused", !hb::ParseTexture(head, sizeof(head), 1 << 20, &t, &why));
    uint32_t dxgi = 0, block = 0;
    Check("texture: BC7 and BC3 known", hb::Format(251661824, &dxgi, &block) && dxgi == 98 && block == 16 &&
                                            hb::Format(251725824, &dxgi, &block) && dxgi == 77);
}

void TestIndex() {
    namespace ix = hb::index;
    bool sorted = true;
    for (int i = 1; i < ix::kTextureCount; ++i) sorted = sorted && ix::kTextures[i - 1].hash < ix::kTextures[i].hash;
    Check("index: the textures sorted by hash", sorted && ix::kTextureCount > 100);
    bool archives = true;
    for (int i = 0; i < ix::kTextureCount; ++i) archives = archives && ix::kTextures[i].archive < ix::kArchiveCount;
    Check("index: every texture's archive listed", archives);
    int found = 0;
    for (const char* n : {"hero_head", "hero_body_hands", "hero_samurai_armor_base_rank_1_2_3", "hero_hair_beard"}) {
        for (int i = 0; i < ix::kMeshCount; ++i) found += std::string(ix::kMeshes[i].name) == n;
    }
    Check("index: the default look's meshes", found == 4);
    Check("index: the torso's colour texture by its name hash (the bar)",
          hb::NameHash("hero_body_torso_mtl.msac|d") == 0xEF9577A4CA73931BULL);
}

// A body's triangles for a look (tools: a mock-up renderer): per part its colour hash, its vertex count, then
// each vertex's place (3 floats) and texture place (2 floats).
void Dump(const std::string& path, const std::vector<hb::Part>& parts) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    for (const hb::Part& p : parts) {
        const uint32_t n = static_cast<uint32_t>(p.vertices.size());
        std::fwrite(&p.colour, 8, 1, f);
        std::fwrite(&n, 4, 1, f);
        for (const auto& v : p.vertices) {
            std::fwrite(v.p, 4, 3, f);
            std::fwrite(v.uv, 4, 2, f);
        }
    }
    std::fclose(f);
    std::printf("  dumped %s\n", path.c_str());
}

// The normals as read and skinned agree with the triangles' own faces (the painter lights by them, and a
// pixel whose normal turns from the eye was not drawn): a wrong decode or skinning turns them at random.
void NormalsAgree(const char* what, const std::vector<hb::Part>& parts) {
    size_t agree = 0, against = 0, tris = 0;
    for (const hb::Part& p : parts) {
        for (size_t t = 0; t + 2 < p.vertices.size(); t += 3) {
            const auto& a = p.vertices[t];
            const auto& b = p.vertices[t + 1];
            const auto& c = p.vertices[t + 2];
            const float e1[3] = {b.p[0] - a.p[0], b.p[1] - a.p[1], b.p[2] - a.p[2]};
            const float e2[3] = {c.p[0] - a.p[0], c.p[1] - a.p[1], c.p[2] - a.p[2]};
            const float f[3] = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
            const float fl = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
            if (!(fl > 1e-6f)) continue;
            float d = 0.0f;
            for (int k = 0; k < 3; ++k) d += f[k] / fl * (a.n[k] + b.n[k] + c.n[k]) / 3.0f;
            ++tris;
            agree += d > 0.25f;
            against += d < -0.25f;
        }
    }
    const double share = tris ? static_cast<double>(agree) / tris : 0.0;
    std::printf("install: normals (%s): %.1f%% of %zu triangles agree with their face (counter-clockwise), %.1f%% against\n",
                what, share * 100.0, tris, tris ? 100.0 * against / tris : 0.0);
    Check("install: the normals agree with the triangles' faces", share > 0.9);
}

// --install: the default look from a real install, as the game side reads it.
void Install(const std::string& dir, const std::string& dump, uint32_t seed) {
    namespace im = tsv::itemmodel;
    namespace ix = hb::index;
    const auto t0 = std::chrono::steady_clock::now();
    im::Archives archives([dir](const std::string& name) -> tsv::classbank::FileRead {
        FILE* f = std::fopen((dir + "/cache_pc/psarc/" + name).c_str(), "rb");
        if (!f) return tsv::classbank::FileRead();
        return [f](uint64_t offset, void* dst, size_t n) {
            if (_fseeki64(f, static_cast<long long>(offset), SEEK_SET) != 0) return false;
            return std::fread(dst, 1, n, f) == n;
        };
    });
    const auto entry = [&](const char* archive, const uint8_t md5[16], uint32_t size, std::vector<uint8_t>* out,
                           const char** why) {
        tsv::classbank::Dsar* d = archives.Get(archive, why);
        if (!d) return false;
        auto read = [d](uint64_t off, uint8_t* dst, size_t n) { return d->Read(off, dst, n); };
        tsv::classbank::Entry e;
        if (!tsv::classbank::FindEntry(read, md5, &e, why)) return false;
        if (e.size != size) return (*why = "size", false);
        out->resize(static_cast<size_t>(e.size));
        return d->Read(e.offset, out->data(), out->size());
    };
    const auto colour = [](uint64_t h) {
        for (int i = 0; i < ix::kTextureCount; ++i) {
            if (ix::kTextures[i].hash == h) return true;
        }
        return false;
    };
    std::vector<uint8_t> package;
    hb::Package pkg;
    const char* why = "";
    const bool read = entry(ix::kPackageArchive, ix::kPackageMd5, ix::kPackageSize, &package, &why) &&
                      hb::ParsePackage(package.data(), package.size(), colour, &pkg, &why);
    std::printf("install: /hero.xpps %s (%s): %zu joints, %zu records, %d materials, %d with a colour texture\n",
                read ? "read" : "NOT read", why, pkg.joints.size(), pkg.records.size(), pkg.materials, pkg.coloured);
    Check("install: the package read, Jin's 655 joints", read && pkg.joints.size() == 655);
    if (!read) return;
    const std::vector<hb::M4> rest = hb::RestPose(pkg.joints);
    Check("install: the hips at 100.7 cm", Near(rest[3].m[2][3], 100.65f, 0.1f));
    const std::vector<hb::M4> pose = hb::DeadPose(pkg.joints, rest);
    Check("install: the left hand lowered to below the hips", pose[513].m[2][3] < 100.0f && rest[513].m[2][3] > 130.0f);
    std::vector<hb::M4> skin(rest.size());
    for (size_t j = 0; j < rest.size(); ++j) skin[j] = hb::Mul(pose[j], hb::Inverse(rest[j]));
    // The fallen samurai's look (DeadSamuraiGame.cpp kDefaultLook): the broken samurai armour.
    const char* look[] = {"hero_head", "hero_hair_beard", "hero_hair_sakai_rank1", "hero_body_hands",
                          "hero_samurai_armor_broken", "hero_samurai_armor_broken_rank_1_shirt",
                          "hero_samurai_armor_broken_shoulder_anim",
                          "hero_samurai_armor_footwear_all_ranks", "hero_body_l_lower_arm",
                          "hero_body_r_lower_arm"};
    std::vector<hb::Part> parts;
    std::vector<std::vector<uint8_t>> meshBytes;
    int meshes = 0, unskinned = 0;
    for (const char* name : look) {
        const ix::File* f = nullptr;
        for (int i = 0; i < ix::kMeshCount; ++i) {
            if (std::string(ix::kMeshes[i].name) == name) f = &ix::kMeshes[i];
        }
        const size_t first = parts.size();
        std::vector<uint8_t> x;
        hb::MeshInfo info;
        const char* mwhy = "not indexed";
        const bool ok = f && entry("gapack_meshes.psarc", f->md5, f->size, &x, &mwhy) &&
                        hb::SkinMesh(x.data(), x.size(), pkg, skin, 25000, &parts, &info, &mwhy, &rest);
        // Each mesh's own height above the lowest point of the body so far (a piece left standing shows here).
        float zlo = 1e30f, zhi = -1e30f;
        for (size_t k = first; k < parts.size(); ++k) {
            for (const auto& v : parts[k].vertices) {
                zlo = std::min(zlo, v.p[2]);
                zhi = std::max(zhi, v.p[2]);
            }
        }
        std::printf("  %-40s %s class %2d, %2d part(s), %6d triangles, %d unskinned, %3d cloth joints, z %.0f..%.0f\n",
                    name, ok ? "read" : mwhy, info.cls, info.parts, info.triangles, info.unskinned, info.cloth, zlo, zhi);
        meshes += ok;
        unskinned += info.unskinned;
        if (ok) meshBytes.push_back(std::move(x));
    }
    Check("install: every mesh of the default look read and skinned", meshes == static_cast<int>(sizeof(look) / sizeof(look[0])));
    float extent[3];
    bool turned = false;
    hb::Centre(&parts, extent, &turned);
    std::printf("install: lying, box %.0f x %.0f x %.0f cm%s\n", extent[0], extent[1], extent[2], turned ? " (turned)" : "");
    Check("install: lying, about his height long and less than half a metre high",
          extent[0] > 150.0f && extent[0] < 220.0f && extent[2] < 60.0f);
    NormalsAgree("the laid-out pose", parts);
    if (!dump.empty()) Dump(dump + "_laid.bin", parts);
    // The ragdoll: settled on the game's grid of flat ground and of a 15-degree slope, skinned, set on it.
    namespace fr = tsv::fallen;
    for (int ground = 0; ground < 3; ++ground) {
        const char* names[] = {"flat", "slope", "slope2"};
        fr::Field f = fr::GameGrid();
        for (int k = 0; k < f.nx * f.ny; ++k) {
            float x, y;
            fr::Spot(f, k, &x, &y);
            f.h[k] = ground == 0 ? 0.0f : std::tan(15.0f * 3.14159265f / 180.0f) * (ground == 1 ? x : -y);
            f.has[k] = 1;
        }
        int answered = 0;
        const char* fwhy = "";
        fr::Complete(&f, 0.0f, &answered, &fwhy);
        fr::Result r;
        const auto r0 = std::chrono::steady_clock::now();
        const bool settled = fr::Settle(pkg.joints, rest, pose, f, seed + static_cast<uint32_t>(ground), &r);
        const double rms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - r0).count();
        if (!settled) {
            std::printf("install: ragdoll on %s NOT settled (%s)\n", names[ground], r.why);
            Check("install: the ragdoll settles", false);
            continue;
        }
        // Every joint of the limbs as far from its bone as at rest (within 1.5 cm): the bone's points and its
        // joints moved together.
        {
            static constexpr int kSeg[][4] = {{499, 505, fr::kLSh, fr::kLElbow},   {505, 513, fr::kLElbow, fr::kLWrist},
                                              {546, 553, fr::kRSh, fr::kRElbow},   {553, 561, fr::kRElbow, fr::kRWrist},
                                              {595, 596, fr::kLHip, fr::kLKnee},   {596, 597, fr::kLKnee, fr::kLAnkle},
                                              {616, 617, fr::kRHip, fr::kRKnee},   {617, 618, fr::kRKnee, fr::kRAnkle}};
            float worst = 0.0f;
            int worstJoint = -1;
            for (const auto& sg : kSeg) {
                for (int j = sg[0]; j < sg[1]; ++j) {
                    float at[3] = {rest[j].m[0][3], rest[j].m[1][3], rest[j].m[2][3]}, o[3];
                    hb::Apply(r.skin[j], at, 1.0f, o);
                    const auto off = [](fr::V3 p, fr::V3 a, fr::V3 b) {
                        const fr::V3 ab = b - a;
                        const float t = std::max(0.0f, std::min(1.0f, fr::Dot(p - a, ab) / fr::Dot(ab, ab)));
                        return fr::Len(p - (a + ab * t));
                    };
                    const fr::V3 r0{rest[sg[0]].m[0][3], rest[sg[0]].m[1][3], rest[sg[0]].m[2][3]};
                    const fr::V3 r1{rest[sg[1]].m[0][3], rest[sg[1]].m[1][3], rest[sg[1]].m[2][3]};
                    const float d = std::fabs(off(fr::V3{o[0], o[1], o[2]}, r.p[sg[2]], r.p[sg[3]]) -
                                              off(fr::V3{at[0], at[1], at[2]}, r0, r1));
                    if (d > worst) {
                        worst = d;
                        worstJoint = j;
                    }
                }
            }
            std::printf("install: the limbs' joints on their bones: the most moved off %.2f cm (joint %d)\n", worst, worstJoint);
            Check("install: the limbs' joints on their bones", worst < 1.5f);
        }
        const std::vector<hb::M4> rskin = fr::ForSkinMesh(r.skin);
        std::vector<hb::Part> rparts;
        int rmeshes = 0;
        for (const auto& x : meshBytes) {
            hb::MeshInfo info;
            const char* mwhy = "";
            rmeshes += hb::SkinMesh(x.data(), x.size(), pkg, rskin, 25000, &rparts, &info, &mwhy, &rest);
        }
        float shift = 0.0f, under = 0.0f, box[3] = {};
        fr::OnGround(&rparts, f, 2.0f, &shift, &under, box);
        std::printf("install: ragdoll on %s (slope %.0f deg): settled in %d steps (%.0f ms), on its %s, hips %.0f cm over "
                    "the ground; %d meshes skinned, moved %+.1f cm onto the ground, %.2f%% of vertices more than 3 cm "
                    "under it, box %.0f x %.0f x %.0f cm\n",
                    names[ground], fr::SlopeDegrees(f), r.steps, rms, fr::LyingName(r.lying), r.hipsAbove, rmeshes,
                    shift, under * 100.0f, box[0], box[1], box[2]);
        Check("install: the ragdoll's meshes skinned", rmeshes == static_cast<int>(meshBytes.size()));
        Check("install: the ragdoll's body on the ground (few vertices under it, a small move)",
              under < 0.05f && std::fabs(shift) < 15.0f);
        Check("install: the ragdoll's body lies low", ground != 0 || box[2] < 60.0f);
        NormalsAgree(names[ground], rparts);
        // Its light baked as the game side does (DeadSamuraiGame.cpp BakeLight; render/MeshOcclusion.h).
        if (ground == 0 || ground == 1) {
            std::vector<tsv::gadgetmesh::Vertex> all, shade;
            for (const hb::Part& p : rparts) all.insert(all.end(), p.vertices.begin(), p.vertices.end());
            tsv::meshocclusion::Stats st;
            const auto b0 = std::chrono::steady_clock::now();
            const bool baked = tsv::meshocclusion::Bake(&all, [&f](float x, float y) { return f.At(x, y); }, &shade, &st);
            const double bms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - b0).count();
            // The side he lies on: the vertices within 3 cm of the ground facing down. His top: the highest
            // vertices of each 3 cm column (nothing of his over them) facing up, 15 cm or more over the ground.
            double under = 0.0, top = 0.0;
            int nUnder = 0, nTop = 0;
            std::unordered_map<int64_t, float> highest;
            const auto column = [](const tsv::gadgetmesh::Vertex& v) {
                return (static_cast<int64_t>(std::floor(v.p[0] / 3.0f)) << 32) ^
                       static_cast<int64_t>(static_cast<int32_t>(std::floor(v.p[1] / 3.0f)));
            };
            for (const auto& v : all) {
                auto it = highest.find(column(v));
                if (it == highest.end()) highest.emplace(column(v), v.p[2]);
                else it->second = std::max(it->second, v.p[2]);
            }
            for (const auto& v : all) {
                const float g = v.p[2] - f.At(v.p[0], v.p[1]);
                if (g < 3.0f && v.n[2] < -0.5f) under += v.o[3], ++nUnder;
                if (g > 15.0f && v.n[2] > 0.7f && v.p[2] > highest[column(v)] - 1.0f) top += v.o[3], ++nTop;
            }
            std::printf("install: light baked on %s in %.0f ms (%s): %d unique vertices, grid %d x %d x %d, the sky's "
                        "share %.0f%% on average, %.0f%% in deep shade; facing down on the ground %.0f%% (%d), facing up "
                        "on top %.0f%% (%d); its shade %d vertices, darkest %.0f%%\n",
                        names[ground], bms, baked ? "ok" : st.why, st.unique, st.cells[0], st.cells[1], st.cells[2],
                        st.meanOpen * 100.0f, st.deepShare * 100.0f, nUnder ? 100.0 * under / nUnder : -1.0, nUnder,
                        nTop ? 100.0 * top / nTop : -1.0, nTop, st.shadeVertices, st.shadeMost * 100.0f);
            Check("install: the body's light baked", baked);
            Check("install: baked within 2 s (a worker at the lowest priority, once)", bms < 2000.0);
            Check("install: the side on the ground dark, the top open",
                  nUnder > 0 && nTop > 0 && under / nUnder < 0.2 && top / nTop > 0.6);
            Check("install: its shade on the ground", st.shadeVertices > 0 && st.shadeMost > 0.4f);
            if (!dump.empty() && ground == 0) {
                if (FILE* bf = std::fopen((dump + "_baked.vtx").c_str(), "wb")) {
                    std::fwrite(shade.data(), sizeof(tsv::gadgetmesh::Vertex), shade.size(), bf);
                    std::fwrite(all.data(), sizeof(tsv::gadgetmesh::Vertex), all.size(), bf);
                    std::fclose(bf);
                    std::printf("  dumped %s_baked.vtx (%zu vertices, its shade first)\n", dump.c_str(),
                                shade.size() + all.size());
                }
            }
        }
        if (!dump.empty()) {
            Dump(dump + "_" + names[ground] + ".bin", rparts);
            if (FILE* pf = std::fopen((dump + "_" + names[ground] + ".pts").c_str(), "wb")) {
                for (int i = 0; i < fr::kPoints; ++i) {
                    const float v[3] = {r.p[i].x, r.p[i].y, r.p[i].z + shift};
                    std::fwrite(v, 4, 3, pf);
                }
                std::fclose(pf);
            }
            if (FILE* sf = std::fopen((dump + "_" + names[ground] + ".skin").c_str(), "wb")) {
                for (const hb::M4& m : r.skin) {
                    float v[16];
                    for (int i = 0; i < 4; ++i) {
                        for (int k = 0; k < 4; ++k) v[i * 4 + k] = m.m[i][k];
                    }
                    v[3] += 0.0f;
                    std::fwrite(v, 4, 16, sf);
                }
                std::fclose(sf);
            }
        }
    }
    std::unordered_map<uint64_t, bool> textures;
    int coloured = 0, parsed = 0, total = 0;
    uint64_t bytes = 0;
    for (const hb::Part& p : parts) {
        coloured += p.colour != 0;
        if (!p.colour || textures.count(p.colour)) continue;
        const ix::Texture* t = nullptr;
        for (int i = 0; i < ix::kTextureCount; ++i) {
            if (ix::kTextures[i].hash == p.colour) t = &ix::kTextures[i];
        }
        std::vector<uint8_t> b;
        hb::Texture tex;
        const char* twhy = "";
        const bool ok = t && entry(ix::kArchives[t->archive], t->md5, t->size, &b, &twhy) &&
                        hb::ParseTexture(b.data(), b.size(), b.size(), &tex, &twhy);
        textures[p.colour] = ok;
        ++total;
        parsed += ok;
        if (ok) bytes += tex.bytes;
        if (!ok) std::printf("  texture %016llX NOT read: %s\n", static_cast<unsigned long long>(p.colour), twhy);
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::printf("install: %zu parts (%d with a colour texture), %d of %d textures read (%.1f MB as stored), %.0f ms\n",
                parts.size(), coloured, parsed, total, bytes / 1048576.0, ms);
    Check("install: every part's colour texture read", parsed == total && total > 0);
}

}  // namespace

int main(int argc, char** argv) {
    TestMatrices();
    TestPose();
    TestTexture();
    TestIndex();
    std::string install, dump;
    uint32_t seed = 0xC0FFEEu;
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::string(argv[i]) == "--install") install = argv[i + 1];
        if (std::string(argv[i]) == "--dump") dump = argv[i + 1];
        if (std::string(argv[i]) == "--seed") seed = static_cast<uint32_t>(std::strtoul(argv[i + 1], nullptr, 0));
    }
    if (!install.empty()) Install(install, dump, seed);
    std::printf("hero_body_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
