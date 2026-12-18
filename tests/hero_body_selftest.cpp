// Offline checks for the dead samurai's own look (src/game/HeroBody.h, docs/SPIRIT-CREATOR.md stage C):
// the matrices, the rest pose of a small skeleton, the dead pose's turns, the laying down, a texture's
// header and mip chain, the index's tables; with --install <game dir>, the whole default look read from
// that install (read only) as the game side does: the package, the skeleton, every mesh skinned, every
// colour texture's header.
//   build\bin\hero_body_selftest.exe [--install <game dir>]

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#include "game/ClassBank.h"
#include "game/HeroBody.h"
#include "game/HeroBodyIndex.h"
#include "game/ItemModelLoad.h"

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

// --install: the default look from a real install, as the game side reads it.
void Install(const std::string& dir) {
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
                          "hero_samurai_armor_footwear_all_ranks"};
    std::vector<hb::Part> parts;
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
                        hb::SkinMesh(x.data(), x.size(), pkg, skin, 25000, &parts, &info, &mwhy);
        // Each mesh's own height above the lowest point of the body so far (a piece left standing shows here).
        float zlo = 1e30f, zhi = -1e30f;
        for (size_t k = first; k < parts.size(); ++k) {
            for (const auto& v : parts[k].vertices) {
                zlo = std::min(zlo, v.p[2]);
                zhi = std::max(zhi, v.p[2]);
            }
        }
        std::printf("  %-40s %s class %2d, %2d part(s), %6d triangles, %d unskinned, z %.0f..%.0f\n", name,
                    ok ? "read" : mwhy, info.cls, info.parts, info.triangles, info.unskinned, zlo, zhi);
        meshes += ok;
        unskinned += info.unskinned;
    }
    Check("install: every mesh of the default look read and skinned", meshes == static_cast<int>(sizeof(look) / sizeof(look[0])));
    float extent[3];
    bool turned = false;
    hb::Centre(&parts, extent, &turned);
    std::printf("install: lying, box %.0f x %.0f x %.0f cm%s\n", extent[0], extent[1], extent[2], turned ? " (turned)" : "");
    Check("install: lying, about his height long and less than half a metre high",
          extent[0] > 150.0f && extent[0] < 220.0f && extent[2] < 60.0f);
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
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::string(argv[i]) == "--install") Install(argv[i + 1]);
    }
    std::printf("hero_body_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
