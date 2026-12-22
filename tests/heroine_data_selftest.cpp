// Offline checks for the female samurai's data (docs/FEMALE-SAMURAI.md section 7): her looks
// (src/game/HeroineLooks.h), her own view (HeroineView.h) and her voice rule (HeroineVoice.h),
// against the counts tools/heroine_rig_report.py reads from the player's own heroine.xpps. With
// --install <game dir>, her package and the meshes of every look and helmet offered on her rows
// read from that install (read only; nothing kept): the table's groups against her index, and
// how far up her body each look and helmet reaches (a look must dress her from the feet to the
// shoulders, a helmet stay on her head).
//
//   build\bin\heroine_data_selftest.exe [--install <game dir>]

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "game/ClassBank.h"
#include "game/HeroBody.h"
#include "game/HeroineLooks.h"
#include "game/HeroineView.h"
#include "game/HeroineVoice.h"
#include "game/ItemModelLoad.h"

using namespace tsv;
using namespace tsv::heroine;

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

bool Near(float a, float b, float eps = 0.006f) { return std::fabs(a - b) <= eps; }

int KindCount(Kind k) {
    int n = 0;
    for (const Group& g : kGroups) n += g.kind == k ? 1 : 0;
    return n;
}

bool Contains(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }

bool InHeroMeshes(const char* name) {
    for (const char* m : creator::kHeroMeshes) {
        if (std::strcmp(m, name) == 0) return true;
    }
    return false;
}

bool IsUnnamed(uint64_t h) {
    for (const Unnamed& u : kUnnamed) {
        if (u.hash == h) return true;
    }
    return false;
}

const creator::GroupWant* Find(const std::vector<creator::GroupWant>& plan, const char* word) {
    const uint64_t h = heroine::detail::WordHash(word);
    for (const creator::GroupWant& g : plan) {
        if (g.hash == h) return &g;
    }
    return nullptr;
}
bool Shown(const std::vector<creator::GroupWant>& plan, const char* word) {
    const creator::GroupWant* g = Find(plan, word);
    return g && g->want == creator::Want::Show;
}
bool Hidden(const std::vector<creator::GroupWant>& plan, const char* word) {
    const creator::GroupWant* g = Find(plan, word);
    return g && g->want == creator::Want::Hide;
}
int ShownCount(const std::vector<creator::GroupWant>& plan) {
    int n = 0;
    for (const creator::GroupWant& g : plan) n += g.want == creator::Want::Show ? 1 : 0;
    return n;
}

creator::Look With(Row r, const char* key) {
    creator::Look l;
    l.body = kHeroineKey;
    l.pick[static_cast<int>(r)] = HerOptionIndex(r, key);
    return l;
}

// The face-scan actors' surnames in the brow groups' names: never in player text or save keys.
// ("lin", "chen", "alpha" alone would match ordinary words: "blindfold".)
constexpr const char* kActorWords[] = {"chenlynn", "chungcharlet", "kawamura", "chihiro", "linchristine", "christine",
                                       "misawa", "yoko", "takahashi", "lynn", "charlet"};

// --- --install: her looks measured on the player's own install ----------------------------------

namespace hb = tsv::herobody;
namespace im = tsv::itemmodel;

// Her package in gapack_misc_h.psarc and the mesh files of her looks' and helmets' groups in
// gapack_meshes.psarc, by their entries' name hashes (MD5 of "/heroine.xpps" and of
// "/meshes/heroine_<name>.xmesh"): names, nothing of the content.
constexpr uint8_t kPackageMd5[16] = {0x68, 0xF7, 0x6B, 0x21, 0xEB, 0x64, 0x69, 0x65,
                                     0x18, 0xFC, 0x4F, 0x90, 0x9B, 0xD7, 0xC0, 0x09};
constexpr uint64_t kIndexAt = 0x146470;  // her group index in heroine.xpps: 190 rows {hash, offset}
struct MeshFile {
    const char* name;  // past "heroine_"
    uint8_t md5[16];
};
constexpr MeshFile kMeshFiles[] = {
    {"archer_hat_hair", {0x47, 0xE9, 0xC8, 0x7A, 0xF7, 0xA3, 0x35, 0x80, 0xE7, 0x2D, 0xFD, 0x25, 0x10, 0xF1, 0x73, 0x65}},
    {"archer_hat_rank2_3", {0x3B, 0x2A, 0xE0, 0x1F, 0x28, 0x53, 0xF6, 0x86, 0x89, 0x2C, 0xD8, 0xD2, 0x9A, 0x8D, 0xCA, 0x73}},
    {"archer_hat_rank2_strap_end", {0xF9, 0xFF, 0x70, 0x2C, 0x05, 0xB2, 0xDA, 0xA4, 0xD1, 0x24, 0x86, 0x82, 0x8A, 0x52, 0x83, 0x4E}},
    {"archer_hat_rank2_straps", {0x86, 0x93, 0x05, 0xA1, 0xF8, 0x6C, 0x0C, 0xC2, 0xC0, 0xC4, 0xA7, 0x48, 0x26, 0x06, 0x67, 0x60}},
    {"archer_hat_rank3", {0x99, 0x4E, 0x92, 0x03, 0x79, 0xB0, 0x36, 0x02, 0x37, 0xFE, 0x6D, 0x48, 0xA9, 0xBA, 0x2C, 0x64}},
    {"archer_hat_rank3_strap_06", {0xE1, 0x06, 0xB1, 0x88, 0x82, 0x69, 0x5B, 0xB5, 0x6D, 0x5A, 0xEB, 0xE7, 0x52, 0x01, 0xDC, 0x19}},
    {"archer_hat_rank3_straps", {0x4F, 0xED, 0x74, 0xB1, 0x74, 0xF0, 0x26, 0x32, 0x06, 0x05, 0xF6, 0x1E, 0x85, 0xE1, 0xAA, 0x96}},
    {"ghost_headband", {0x57, 0x77, 0xA8, 0xB1, 0xB3, 0xA7, 0xF5, 0x10, 0x41, 0xA3, 0xCB, 0x32, 0x31, 0x56, 0xA0, 0xF9}},
    {"ghost_headband_dynamics", {0x63, 0xC9, 0x9D, 0xD4, 0xD6, 0xF4, 0x6C, 0x84, 0x20, 0x3F, 0x6B, 0xD3, 0x31, 0x66, 0xA6, 0x33}},
    {"jpf_body_arms_l", {0x03, 0xA7, 0x44, 0x0B, 0xC7, 0x9D, 0x8B, 0xAF, 0x03, 0xF2, 0x66, 0x7E, 0xCB, 0xA1, 0xAB, 0x4C}},
    {"jpf_body_arms_r", {0x11, 0x9C, 0x4C, 0xEA, 0x09, 0xA5, 0x11, 0x64, 0xA4, 0x74, 0x0A, 0x36, 0xB9, 0x46, 0xF4, 0x61}},
    {"jpf_hunter_blindfold", {0xEB, 0x77, 0xF9, 0x0B, 0x71, 0x97, 0x1E, 0x69, 0xBA, 0x44, 0x95, 0x8C, 0x5F, 0xC4, 0x1E, 0x21}},
    {"jpf_hunter_headband_01", {0x5C, 0x68, 0x51, 0x43, 0x36, 0x45, 0x85, 0x82, 0x0E, 0x01, 0x8C, 0x4F, 0x2C, 0xA1, 0x91, 0x82}},
    {"jpf_hunter_headband_02", {0xD2, 0xC4, 0x28, 0xB0, 0x9A, 0x74, 0x67, 0x0B, 0xB2, 0xDB, 0x48, 0x74, 0x28, 0x2E, 0xC9, 0x07}},
    {"jpf_hunter_headband_03", {0x47, 0x09, 0x21, 0x48, 0xBE, 0xBB, 0xA2, 0xDD, 0x7F, 0x59, 0x27, 0x63, 0x44, 0x82, 0x43, 0x9D}},
    {"jpf_hunter_headband_04", {0x52, 0x0D, 0x97, 0x4F, 0x10, 0x7A, 0xFD, 0x31, 0xFF, 0xAC, 0x42, 0x54, 0x1F, 0x51, 0xAB, 0x27}},
    {"legends_ash", {0xC0, 0x9C, 0x2E, 0x90, 0xDA, 0xC3, 0x33, 0xB8, 0x9A, 0x80, 0x97, 0x69, 0x7A, 0xB8, 0xB6, 0x87}},
    {"legends_blood", {0x93, 0xE1, 0xC0, 0x4F, 0x7F, 0x96, 0x34, 0x10, 0x99, 0x18, 0x79, 0x6C, 0x61, 0x47, 0x49, 0x2B}},
    {"legends_ink", {0x26, 0x80, 0x07, 0x2C, 0xEC, 0x28, 0x64, 0x62, 0xDF, 0xFA, 0x04, 0x35, 0x9E, 0xE7, 0xA7, 0xF3}},
    {"masako_body_arms_elbow", {0x27, 0x9D, 0xC2, 0x31, 0x48, 0x2B, 0xE1, 0xA7, 0x45, 0x8A, 0xC6, 0x1F, 0x73, 0xC4, 0x9D, 0xC5}},
    {"masako_body_hands_gloved", {0x9A, 0x9E, 0x0B, 0xCA, 0x90, 0xC8, 0x72, 0x49, 0x2A, 0x77, 0x6C, 0xB3, 0x4E, 0xC0, 0xC3, 0x6B}},
    {"masako_grp", {0xE8, 0x62, 0x73, 0x2A, 0xE0, 0xE9, 0x06, 0xC2, 0x48, 0x91, 0x5A, 0x35, 0xCB, 0x7B, 0xD2, 0x4C}},
    {"ped_female_body_arms_r", {0x5A, 0xAD, 0x2F, 0xB8, 0x1D, 0x05, 0x6A, 0xA5, 0x3E, 0x9C, 0xD8, 0xED, 0x12, 0x14, 0xE3, 0x5C}},
    {"ped_female_body_hands_l", {0x69, 0xC1, 0xE6, 0x28, 0x4D, 0xEF, 0x5A, 0xB2, 0x3B, 0x85, 0x04, 0xB9, 0xD2, 0x6D, 0xC1, 0xE2}},
    {"ped_female_body_hands_r", {0xE7, 0xD4, 0x32, 0x5A, 0x37, 0x7B, 0x99, 0x33, 0x66, 0xCB, 0xC5, 0x70, 0x96, 0x46, 0x66, 0xAF}},
    {"reiko_body_upper_arms", {0xD0, 0xD9, 0xBE, 0xED, 0xF7, 0x02, 0x2F, 0x44, 0x43, 0xF1, 0xA6, 0x44, 0x1F, 0xBA, 0x0B, 0x81}},
    {"reiko_default_visibility", {0x5E, 0xC9, 0xBB, 0x6E, 0x07, 0x28, 0xB7, 0x1A, 0x04, 0x4B, 0xB8, 0x74, 0x12, 0x08, 0xEB, 0x1A}},
    {"reiko_hunter_overgrowth", {0x9E, 0xB3, 0x36, 0x97, 0xCB, 0x5A, 0x52, 0x54, 0x50, 0xF6, 0x27, 0x27, 0xCA, 0x3C, 0xD2, 0xA2}},
    {"reiko_hunter_overgrowth_headband", {0x58, 0xE9, 0xC9, 0x7F, 0x8C, 0xAA, 0x7F, 0xEC, 0x13, 0x35, 0xB4, 0x77, 0xFC, 0x1B, 0xE3, 0x2B}},
    {"reiko_raid", {0x7C, 0x39, 0x03, 0xC4, 0x79, 0xCD, 0xBD, 0x74, 0xDF, 0x87, 0x3B, 0xFD, 0xAB, 0xE6, 0x93, 0x84}},
    {"ronin_armor_rank_2", {0xD7, 0x29, 0x05, 0x64, 0xF3, 0xCF, 0x01, 0x5A, 0x80, 0xC0, 0x83, 0x18, 0x2A, 0x14, 0xBA, 0x01}},
    {"sakai_rank1_helmet", {0xE8, 0x78, 0x12, 0xD7, 0x2A, 0x06, 0x0A, 0xDB, 0x1D, 0x74, 0xC1, 0x3F, 0x44, 0xAE, 0x04, 0x4D}},
    {"sakai_rank1_helmet_dynamics", {0x7D, 0x58, 0xAE, 0x19, 0x6D, 0xE1, 0x66, 0x21, 0x8F, 0x1C, 0xBC, 0x0F, 0xFF, 0x59, 0xDB, 0x35}},
    {"samurai_guardian_costume", {0xC1, 0x74, 0xCC, 0x17, 0x07, 0xC0, 0x1B, 0x87, 0x6C, 0xE5, 0x81, 0xA7, 0x15, 0x53, 0x8D, 0xEF}},
    {"samurai_helmet_rank_5_legends", {0x45, 0x48, 0x66, 0x3B, 0xE6, 0xE0, 0x18, 0x29, 0x2E, 0xF7, 0x60, 0x17, 0x58, 0x90, 0x04, 0xC6}},
    {"shimura_rank3_helmet", {0xAD, 0xE3, 0xEB, 0xCE, 0xE3, 0xC4, 0x09, 0x5D, 0xA6, 0x26, 0x7B, 0xF9, 0xE3, 0xA1, 0x33, 0x29}},
    {"shimura_rank3_helmet_dynamics", {0x99, 0x03, 0xB2, 0x1D, 0x58, 0xEC, 0x70, 0x8E, 0xF8, 0xF6, 0x68, 0x9E, 0xF3, 0x7C, 0xD0, 0xD9}},
};

struct Span {
    float lo = 1e30f, hi = -1e30f;
    bool Any() const { return lo <= hi; }
    void Add(const Span& o) {
        lo = std::min(lo, o.lo);
        hi = std::max(hi, o.hi);
    }
};

struct Install {
    std::vector<uint8_t> pkgBytes;
    hb::Package pkg;
    std::vector<uint64_t> parts;  // the package's parts in order: each its submesh's hash
    uint64_t start = 0;           // the package's data section
    std::vector<std::vector<uint8_t>> files;
    std::vector<std::vector<im::Sub>> subs;
    std::vector<hb::M4> rest, skin;

    template <typename T>
    T Get(uint64_t at) const {
        T v{};
        if (at + sizeof(T) <= pkgBytes.size()) std::memcpy(&v, pkgBytes.data() + at, sizeof(T));
        return v;
    }
    // The package's mesh list in order (HeroBody.h ParsePackage's asset head: +128 the list, +136
    // its count; a mesh's hash at +80): the model's part ranges count in it.
    bool ReadParts() {
        const uint64_t list = Get<uint32_t>(24);
        start = Get<uint32_t>(40);
        const uint32_t entries = Get<uint32_t>(list + 8);
        uint64_t head = 0;
        for (uint32_t e = 0; e < entries && e < 4096 && !head; ++e) {
            const uint64_t at = list + 48 + 40ull * e;
            if (Get<uint32_t>(at) != 2) continue;
            uint64_t p = start + Get<uint32_t>(at + 8);
            const uint64_t end = std::min<uint64_t>(p + Get<uint32_t>(at + 4), pkgBytes.size());
            while (p + 8 <= end && !head) {
                if (std::memcmp(pkgBytes.data() + p, " DIC", 4) == 0) {
                    for (uint32_t k = 0; k < Get<uint32_t>(p + 8) && k < 100000; ++k) {
                        const uint64_t h = Get<uint64_t>(p + 24 + 16ull * k);
                        if (h == hb::kAssetTypes[0] || h == hb::kAssetTypes[1]) {
                            head = start + Get<uint64_t>(p + 16 + 16ull * k) - 16 + 64;
                            break;
                        }
                    }
                }
                p += 8 + static_cast<uint64_t>(Get<uint32_t>(p + 4));
            }
        }
        if (!head) return false;
        const uint64_t at = Get<uint64_t>(head + 128), n = Get<uint64_t>(head + 136);
        for (uint64_t i = 0; i < n && i < 100000; ++i) parts.push_back(Get<uint64_t>(start + Get<uint64_t>(start + at + 8 * i) + 80));
        return !parts.empty();
    }
    // The index's rows of `hash`: each row's part range.
    std::vector<std::pair<int, int>> Rows(uint64_t hash) const {
        std::vector<std::pair<int, int>> out;
        for (int i = 0; i < kIndexRows; ++i) {
            if (Get<uint64_t>(kIndexAt + 16ull * i) != hash) continue;
            const uint64_t rec = start + Get<uint64_t>(kIndexAt + 16ull * i + 8);
            out.push_back({Get<uint16_t>(rec), Get<uint16_t>(rec + 2)});
        }
        return out;
    }
    // How far up her body (cm, rest pose) the finest level of a group's parts reaches.
    Span Heights(uint64_t hash) {
        std::set<uint64_t> mine;
        for (const auto& r : Rows(hash)) {
            for (int p = r.first; p < r.second && p < static_cast<int>(parts.size()); ++p) mine.insert(parts[p]);
        }
        int finest = 1 << 30;
        for (const auto& f : subs) {
            for (const im::Sub& s : f) {
                if (mine.count(s.hash) && pkg.records.count(s.hash)) finest = std::min(finest, s.Class());
            }
        }
        Span out;
        for (size_t f = 0; f < files.size(); ++f) {
            hb::Package one;
            one.joints = pkg.joints;
            for (const im::Sub& s : subs[f]) {
                if (mine.count(s.hash) && s.Class() == finest && pkg.records.count(s.hash)) one.records[s.hash] = pkg.records.at(s.hash);
            }
            if (one.records.empty()) continue;
            std::vector<hb::Part> skinned;
            hb::MeshInfo info;
            const char* why = "";
            if (!hb::SkinMesh(files[f].data(), files[f].size(), one, skin, 1 << 30, &skinned, &info, &why, &rest)) continue;
            for (const hb::Part& p : skinned) {
                for (const auto& v : p.vertices) out.Add({v.p[1], v.p[1]});
            }
        }
        return out;
    }
    Span OptionHeights(const char* meshes, bool headOnly) {
        Span out;
        for (const std::string& w : heroine::detail::Words(meshes)) {
            const Group* g = GroupOf(heroine::detail::WordHash(w));
            if (headOnly && g && g->kind != Kind::Head) continue;  // the hair under a hat
            out.Add(Heights(heroine::detail::WordHash(w)));
        }
        return out;
    }
};

void RunInstall(const std::string& dir) {
    im::Archives archives([dir](const std::string& name) -> tsv::classbank::FileRead {
        FILE* f = std::fopen((dir + "/cache_pc/psarc/" + name).c_str(), "rb");
        if (!f) return tsv::classbank::FileRead();
        return [f](uint64_t offset, void* dst, size_t n) {
            if (_fseeki64(f, static_cast<long long>(offset), SEEK_SET) != 0) return false;
            return std::fread(dst, 1, n, f) == n;
        };
    });
    const auto entry = [&](const char* archive, const uint8_t md5[16], std::vector<uint8_t>* out) {
        const char* why = "";
        tsv::classbank::Dsar* d = archives.Get(archive, &why);
        if (!d) return false;
        auto read = [d](uint64_t off, uint8_t* dst, size_t n) { return d->Read(off, dst, n); };
        tsv::classbank::Entry e;
        if (!tsv::classbank::FindEntry(read, md5, &e, &why)) return false;
        out->resize(static_cast<size_t>(e.size));
        return d->Read(e.offset, out->data(), out->size());
    };
    Install in;
    const char* why = "";
    const bool read = entry("gapack_misc_h.psarc", kPackageMd5, &in.pkgBytes) &&
                      hb::ParsePackage(in.pkgBytes.data(), in.pkgBytes.size(), nullptr, &in.pkg, &why) && in.ReadParts();
    std::printf("install: /heroine.xpps %s (%s): %zu joints, %zu parts\n", read ? "read" : "NOT read", why,
                in.pkg.joints.size(), in.parts.size());
    Check("install: her package read, her 658 joints", read && in.pkg.joints.size() == 658);
    if (!read) return;
    // Her table against her index.
    std::set<uint64_t> known;
    bool table = true;
    for (const Group& g : kGroups) {
        known.insert(g.hash);
        const auto rows = in.Rows(g.hash);
        int parts = 0;
        for (const auto& r : rows) parts = std::max(parts, r.second - r.first);
        if (static_cast<int>(rows.size()) != g.rows || parts != g.parts) {
            std::printf("install: %s: %zu row(s), %d part(s) (the table: %d, %d)\n", g.name, rows.size(), parts, g.rows, g.parts);
            table = false;
        }
    }
    for (const Unnamed& u : kUnnamed) known.insert(u.hash);
    for (int i = 0; i < kIndexRows; ++i) table = table && known.count(in.Get<uint64_t>(kIndexAt + 16ull * i));
    Check("install: her index is the table's (every group's rows and parts)", table);
    // The shoulder pieces: their full rows inside the costume's parts (the costume shows them).
    {
        const auto costume = in.Rows(GroupHash("masako_costume"));
        bool inside = costume.size() == 1;
        for (const char* n : {"masako_l_shoulder_armor", "masako_r_shoulder_armor"}) {
            int full = 0;
            for (const auto& r : in.Rows(GroupHash(n))) {
                if (r.second <= r.first) continue;
                ++full;
                inside = inside && r.first >= costume[0].first && r.second <= costume[0].second;
            }
            inside = inside && full == 1;
        }
        Check("install: each shoulder piece one full row, inside the Samurai costume's parts", inside);
    }
    // Her looks' and helmets' meshes.
    int files = 0;
    for (const MeshFile& m : kMeshFiles) {
        std::vector<uint8_t> x;
        std::vector<im::Sub> s;
        uint64_t buffers = 0;
        if (!entry("gapack_meshes.psarc", m.md5, &x) || !im::ParseXmesh(x.data(), x.size(), &buffers, &s, &why)) {
            std::printf("install: heroine_%s.xmesh NOT read\n", m.name);
            continue;
        }
        ++files;
        in.files.push_back(std::move(x));
        in.subs.push_back(std::move(s));
    }
    Check("install: every mesh file of her looks and helmets read",
          files == static_cast<int>(sizeof(kMeshFiles) / sizeof(kMeshFiles[0])));
    in.rest = hb::RestPose(in.pkg.joints);
    in.skin.resize(in.rest.size());
    for (size_t j = 0; j < in.rest.size(); ++j) in.skin[j] = hb::Mul(in.rest[j], hb::Inverse(in.rest[j]));
    // Every look dresses her from the feet to the shoulders: she has no body under it.
    const Options looks = HerOptions(Row::Look);
    bool dressed = true;
    for (int i = 1; i < looks.count; ++i) {
        const Span s = in.OptionHeights(looks.list[i].meshes, false);
        const bool ok = s.Any() && s.lo < 15.0f && s.hi > 140.0f;
        std::printf("install: look %-14s %5.0f..%5.0f cm%s\n", looks.list[i].key, s.lo, s.hi, ok ? "" : "  NOT her whole body");
        dressed = dressed && ok;
    }
    Check("install: every look dresses her from the feet (under 15 cm) to the shoulders (over 140)", dressed);
    // Every helmet stays on her head (nothing below her chest).
    const Options helmets = HerOptions(Row::Helmet);
    bool head = true;
    for (int i = 2; i < helmets.count; ++i) {
        const Span s = in.OptionHeights(helmets.list[i].meshes, true);
        const bool ok = s.Any() && s.lo > 120.0f;
        std::printf("install: helmet %-12s %5.0f..%5.0f cm%s\n", helmets.list[i].key, s.lo, s.hi, ok ? "" : "  NOT on her head");
        head = head && ok;
    }
    Check("install: every helmet on her head (nothing under 120 cm)", head);
    const Span ronin = in.Heights(GroupHash("heroine_ronin_armor_rank_2"));
    Check("install: the Ronin piece is a hat (all of it over her shoulders, 145 cm)", ronin.Any() && ronin.lo > 145.0f);
}

}  // namespace

int main(int argc, char** argv) {
    // --- Her model's groups against the package (tools/heroine_rig_report.py) -----------------
    Check("groups: 95 named", kGroupCount == 95);
    Check("groups: 93 unnamed", kUnnamedCount == 93);
    int rows = 0;
    for (const Group& g : kGroups) rows += g.rows;
    Check("groups: 97 named rows (two shoulder pieces listed twice)", rows == 97);
    Check("groups: 190 rows in her index, as the report reads", rows + kUnnamedCount == kIndexRows && kIndexRows == 190);
    Check("groups: his index 958", kHeroIndexRows == 958);
    {
        std::set<std::string> names;
        std::set<uint64_t> hashes;
        bool hashOk = true, order = true;
        for (int i = 0; i < kGroupCount; ++i) {
            names.insert(kGroups[i].name);
            hashes.insert(kGroups[i].hash);
            hashOk = hashOk && GroupHash(kGroups[i].name) == kGroups[i].hash;
            // The index's order: by "<name>_grp".
            if (i > 0) order = order && std::string(kGroups[i - 1].name) + "_grp" < std::string(kGroups[i].name) + "_grp";
        }
        Check("groups: names unique", static_cast<int>(names.size()) == kGroupCount);
        Check("groups: hashes unique", static_cast<int>(hashes.size()) == kGroupCount);
        Check("groups: every hash is GameHash(<name>_grp) (the package's own)", hashOk);
        Check("groups: in the index's order (by <name>_grp)", order);
        std::set<uint64_t> unnamed;
        bool apart = true;
        int withParts = 0, withObjects = 0, empty = 0;
        for (const Unnamed& u : kUnnamed) {
            unnamed.insert(u.hash);
            apart = apart && !GroupOf(u.hash);
            withParts += u.parts ? 1 : 0;
            withObjects += u.objects ? 1 : 0;
            empty += !u.parts && !u.objects ? 1 : 0;
        }
        Check("unnamed: hashes unique", static_cast<int>(unnamed.size()) == kUnnamedCount);
        Check("unnamed: none is a named group", apart);
        Check("unnamed: one with parts (the Hunter piece, 12)", withParts == 1 && IsUnnamed(kHunterPieceHash));
        Check("unnamed: 5 with an object only, 87 empty", withObjects == 5 && empty == 87);
    }
    Check("groups: known hashes (report: hero_mask_half_broken, jpf_eyebrow_takahashialpha)",
          GroupHash("hero_mask_half_broken") == 0x81B70CD9D9BB9917ULL &&
              GroupHash("JPF_EYEBROW_TAKAHASHIALPHA") == 0x901EF9DE1C893BEBULL);
    Check("groups: the Samurai costume's 85 parts, the Guardian's 132",
          GroupNamed("masako_costume")->parts == 85 && GroupNamed("samurai_guardian_costume")->parts == 132);

    // Kinds: 1 face, 6 brows, 10 hairs (+ the band, the hair under a hat), 27 masks.
    Check("kinds: 1 face", KindCount(Kind::Face) == 1 && GroupNamed("jpf_01_head")->kind == Kind::Face);
    Check("kinds: 6 brows", KindCount(Kind::Brow) == 6);
    Check("kinds: 12 hair groups (10 hairs, the band, the hat's hair)", KindCount(Kind::Hair) == 12);
    Check("kinds: 27 masks", KindCount(Kind::Mask) == 27);
    Check("kinds: 20 head pieces (the Ronin's hat among them)", KindCount(Kind::Head) == 20 &&
                                                               GroupNamed("heroine_ronin_armor_rank_2")->kind == Kind::Head);
    Check("kinds: 11 outfit, 10 arms, 4 props, 4 crossover",
          KindCount(Kind::Outfit) == 11 && KindCount(Kind::Arms) == 10 && KindCount(Kind::Prop) == 4 &&
              KindCount(Kind::Crossover) == 4);
    {
        bool aloy = true;
        for (const Group& g : kGroups) aloy = aloy && (Contains(g.name, "aloy") == (g.kind == Kind::Crossover));
        Check("kinds: the crossover pieces are exactly the 'aloy' ones", aloy);
    }

    // Shared with his model: 24, all masks, all on his mesh list; nothing else of hers is his.
    Check("shared: 24", kSharedCount == 24);
    {
        bool masks = true, his = true;
        for (const char* s : kShared) {
            const Group* g = GroupNamed(s);
            masks = masks && g && g->kind == Kind::Mask;
            his = his && InHeroMeshes(s);
        }
        Check("shared: each a mask of hers", masks);
        Check("shared: each on the creator's hero mesh list", his);
        int hisOthers = 0;
        for (const Group& g : kGroups) {
            bool shared = false;
            for (const char* s : kShared) shared = shared || std::strcmp(s, g.name) == 0;
            if (!shared && InHeroMeshes(g.name)) ++hisOthers;
        }
        Check("shared: no other group of hers is on his list", hisOthers == 0);
    }

    // --- Her rows' options ---------------------------------------------------------------------
    const Row rows6[] = {Row::Hair, Row::Beard, Row::Look, Row::Mask, Row::Helmet, Row::Sounds};
    for (const Row r : rows6) {
        const Options o = HerOptions(r);
        std::set<std::string> keys;
        bool labels = true, words = true, actors = true, crossover = true;
        for (int i = 0; i < o.count; ++i) {
            keys.insert(o.list[i].key);
            const std::string label = o.list[i].label, key = o.list[i].key;
            labels = labels && !label.empty() && label.size() <= 21;
            std::string lower = label;
            for (char& c : lower) c = (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
            for (const char* a : kActorWords) actors = actors && !Contains(lower, a) && !Contains(key, a);
            for (const std::string& w : heroine::detail::Words(o.list[i].meshes)) {
                const uint64_t h = heroine::detail::WordHash(w);
                const Group* g = GroupOf(h);
                words = words && h && (g || IsUnnamed(h));
                crossover = crossover && !(g && g->kind == Kind::Crossover) && !Contains(w, "aloy");
            }
        }
        char what[96];
        std::snprintf(what, sizeof(what), "row %s: keys unique", HerRowKey(r));
        Check(what, static_cast<int>(keys.size()) == o.count);
        std::snprintf(what, sizeof(what), "row %s: option 0 is the game's own", HerRowKey(r));
        Check(what, o.count > 0 && o.list[0].meshes[0] == '\0' &&
                        (std::strcmp(o.list[0].key, "game") == 0 || std::strcmp(o.list[0].key, "own") == 0));
        std::snprintf(what, sizeof(what), "row %s: labels 1..21 letters", HerRowKey(r));
        Check(what, labels);
        std::snprintf(what, sizeof(what), "row %s: every word a group of hers", HerRowKey(r));
        Check(what, words);
        std::snprintf(what, sizeof(what), "row %s: no actor's name in labels or keys", HerRowKey(r));
        Check(what, actors);
        std::snprintf(what, sizeof(what), "row %s: no crossover piece offered", HerRowKey(r));
        Check(what, crossover);
    }
    Check("rows: the Beard row is her Brows", std::strcmp(HerRowTitle(Row::Beard), "Brows") == 0 &&
                                               std::strcmp(HerRowKey(Row::Beard), "brows") == 0 &&
                                               std::strcmp(HerRowTitle(Row::Hair), "Hair") == 0);
    Check("rows: his lists for his body", OptionsFor(Body::Hero, Row::Hair).list == creator::kHairs &&
                                              OptionsFor(Body::Heroine, Row::Hair).list == kHairs);
    Check("rows: Sounds the creator's own", HerOptions(Row::Sounds).list == creator::kSounds);
    {
        // Every hair offered once, as Hair 1..10; every brow once, as Brows 1..6.
        const Options h = HerOptions(Row::Hair), b = HerOptions(Row::Beard);
        Check("hair: 10 + the game's", h.count == 11);
        Check("brows: 6 + the game's", b.count == 7);
        std::set<std::string> hairs, brows;
        bool numbered = true;
        for (int i = 1; i < h.count; ++i) {
            const std::vector<std::string> w = heroine::detail::Words(h.list[i].meshes);
            numbered = numbered && std::string(h.list[i].label) == "Hair " + std::to_string(i);
            if (!w.empty() && GroupNamed(w[0]) && GroupNamed(w[0])->kind == Kind::Hair) hairs.insert(w[0]);
        }
        for (int i = 1; i < b.count; ++i) {
            const std::vector<std::string> w = heroine::detail::Words(b.list[i].meshes);
            numbered = numbered && std::string(b.list[i].label) == "Brows " + std::to_string(i);
            if (w.size() == 1 && GroupNamed(w[0]) && GroupNamed(w[0])->kind == Kind::Brow) brows.insert(w[0]);
        }
        Check("hair: 10 different hairs", hairs.size() == 10);
        Check("brows: the 6 brow sets", brows.size() == 6);
        Check("hair, brows: numbered labels", numbered);
    }
    {
        // Masks: 25 to pick; the creator's keys keep his meshes but Clan 3 and Elite (hers).
        const Options m = HerOptions(Row::Mask);
        Check("mask: 25 + the game's + none", m.count == 27);
        bool kinds = true, sameAsHis = true;
        for (int i = 2; i < m.count; ++i) {
            for (const std::string& w : heroine::detail::Words(m.list[i].meshes)) kinds = kinds && GroupNamed(w) && GroupNamed(w)->kind == Kind::Mask;
            const int his = creator::OptionIndex(Row::Mask, m.list[i].key);
            if (his > 0 && std::strcmp(m.list[i].key, "sakai_3") != 0 && std::strcmp(m.list[i].key, "elite") != 0) {
                sameAsHis = sameAsHis && std::strcmp(creator::kMasks[his].meshes, m.list[i].meshes) == 0;
            }
        }
        Check("mask: every option a mask of hers", kinds);
        Check("mask: a key of his shows the same mask on her", sameAsHis);
        Check("mask: Clan 3 and Elite are hers",
              std::strcmp(m.list[HerOptionIndex(Row::Mask, "sakai_3")].meshes, "heroine_sakai_armor_rank3_mask") == 0 &&
                  std::strcmp(m.list[HerOptionIndex(Row::Mask, "elite")].meshes, "heroine_samurai_elite_mask") == 0);
        Check("mask: his Kitsune is not hers (the game's own)", HerOptionIndex(Row::Mask, "kitsune") == 0);
        Check("mask: Oni 3", std::strcmp(m.list[HerOptionIndex(Row::Mask, "oni_3")].label, "Oni 3") == 0);
    }
    {
        const Options h = HerOptions(Row::Helmet), l = HerOptions(Row::Look);
        bool kinds = true;
        for (int i = 2; i < h.count; ++i) {
            for (const std::string& w : heroine::detail::Words(h.list[i].meshes)) {
                const Group* g = GroupNamed(w);
                kinds = kinds && g && (g->kind == Kind::Head || w == "heroine_archer_hat_hair");
            }
        }
        Check("helmet: 13 + the game's + hidden; every word a head piece", h.count == 15 && kinds);
        Check("helmet: the Ronin's hat, by his key (kept across a body change)",
              std::strcmp(h.list[HerOptionIndex(Row::Helmet, "ronin_hat_2")].meshes, "heroine_ronin_armor_rank_2") == 0 &&
                  creator::OptionIndex(Row::Helmet, "ronin_hat_2") > 0);
        bool lookKinds = true;
        for (int i = 1; i < l.count; ++i) {
            for (const std::string& w : heroine::detail::Words(l.list[i].meshes)) {
                const Group* g = GroupOf(heroine::detail::WordHash(w));
                lookKinds = lookKinds && ((g && (g->kind == Kind::Outfit || g->kind == Kind::Arms)) ||
                                          heroine::detail::WordHash(w) == kHunterPieceHash);
            }
        }
        Check("look: 8 + the game's; outfit and arm pieces only", l.count == 9 && lookKinds);
        // She has no body under a look (no torso or leg group): a look that shows no whole outfit
        // dresses her in nothing (the Ronin look, a hat alone: "one armor look for the women
        // doesnt work", 2026-12-18).
        bool dressed = true;
        for (int i = 1; i < l.count; ++i) {
            bool whole = false;
            for (const std::string& w : heroine::detail::Words(l.list[i].meshes)) {
                for (const char* o : kWholeOutfits) whole = whole || w == o;
            }
            if (!whole) std::printf("look %s shows no whole outfit\n", l.list[i].key);
            dressed = dressed && whole;
        }
        bool outfits = true;
        for (const char* o : kWholeOutfits) outfits = outfits && GroupNamed(o) && GroupNamed(o)->kind == Kind::Outfit;
        Check("look: every look shows a whole outfit (feet to shoulders)", dressed && outfits);
        Check("look: no Ronin look (her Ronin piece is a hat)", HerOptionIndex(Row::Look, "ronin") == 0);
        // A name listed twice in her index (rows 2: the shoulder pieces) is reached by name on one
        // row only; it is offered only with the costume whose part range holds it.
        bool twins = true;
        for (int i = 1; i < l.count; ++i) {
            const std::vector<std::string> w = heroine::detail::Words(l.list[i].meshes);
            bool costume = false, twin = false;
            for (const std::string& x : w) {
                costume = costume || x == "masako_costume";
                twin = twin || (GroupNamed(x) && GroupNamed(x)->rows > 1);
            }
            twins = twins && (!twin || costume);
        }
        Check("look: a twin-row piece only with the costume that holds it", twins);
        Check("look: no 'Current armour' on her (the game's own)", std::strcmp(l.list[0].label, "game's") == 0);
    }

    // --- The plan of her groups ------------------------------------------------------------------
    creator::Config cfg;
    {
        creator::Look game;
        game.body = kHeroineKey;
        Check("plan: the game's own look touches nothing", HerPlan(game, cfg).empty());
        creator::Config off;
        off.on = false;
        Check("plan: creator off touches nothing", HerPlan(With(Row::Hair, "hair_3"), off).empty());
    }
    {
        const auto p = HerPlan(With(Row::Hair, "hair_3"), cfg);
        Check("plan: Hair 3 shows its hair", Shown(p, "jpf_01_hair_03"));
        Check("plan: Hair 3 hides the 11 others", static_cast<int>(p.size()) == 12 && ShownCount(p) == 1 &&
                                                       Hidden(p, "jpf_hunter_hair") && Hidden(p, "heroine_archer_hat_hair"));
        const auto band = HerPlan(With(Row::Hair, "hair_10"), cfg);
        Check("plan: Hair 10 with its band", Shown(band, "samurai_guardian_kaede_hair") &&
                                                 Shown(band, "samurai_guardian_kaede_hairband") && ShownCount(band) == 2);
    }
    {
        const auto p = HerPlan(With(Row::Beard, "brows_4"), cfg);
        Check("plan: Brows 4 shows one set, hides five", Shown(p, "jpf_eyebrow_linchristine") && ShownCount(p) == 1 &&
                                                             static_cast<int>(p.size()) == 6);
        Check("plan: the face is never touched", !Find(p, "jpf_01_head"));
    }
    {
        const auto p = HerPlan(With(Row::Look, "hunter_moss"), cfg);
        Check("plan: Hunter moss shows the costume, the unnamed piece, the moss and her hunter arms",
              Shown(p, "reiko_costume_upper_body") && Shown(p, "reiko_costume_lower_body") &&
                  Shown(p, "#EDE61A457479B209") && Shown(p, "reiko_hunter_overgrowth") && Shown(p, "reiko_body_hands") &&
                  ShownCount(p) == 7);
        Check("plan: a look hides the other costumes, arms and the crossover",
              Hidden(p, "masako_costume") && Hidden(p, "masako_body_hands_gloved") &&
                  Hidden(p, "reiko_hunter_aloy_costume_lower_body") && Hidden(p, "samurai_guardian_costume"));
        Check("plan: a look never touches her props", !Find(p, "reiko_quiver") && !Find(p, "masako_weapons"));
        const auto s = HerPlan(With(Row::Look, "samurai_ink"), cfg);
        Check("plan: Samurai Ink over the Samurai costume", Shown(s, "masako_costume") && Shown(s, "heroine_legends_ink") &&
                                                               Shown(s, "masako_r_shoulder_armor") &&
                                                               Hidden(s, "#EDE61A457479B209") && ShownCount(s) == 6);
    }
    {
        const auto hidden = HerPlan(With(Row::Helmet, "hidden"), cfg);
        Check("plan: helmet hidden hides every head piece, shows none",
              ShownCount(hidden) == 0 && Hidden(hidden, "heroine_sakai_rank1_helmet") && Hidden(hidden, "jpf_hunter_blindfold") &&
                  Hidden(hidden, "jpf_hunter_aloy_blindfold") && Hidden(hidden, "heroine_archer_hat_hair"));
        const auto hat = HerPlan(With(Row::Helmet, "hat_3"), cfg);
        Check("plan: Hunter hat 3 with its straps and the hair under it",
              Shown(hat, "heroine_archer_hat_rank3") && Shown(hat, "heroine_archer_hat_rank2_3") &&
                  Shown(hat, "heroine_archer_hat_hair") && ShownCount(hat) == 5 && Hidden(hat, "heroine_archer_hat_rank2_straps"));
        const auto ronin = HerPlan(With(Row::Helmet, "ronin_hat_2"), cfg);
        Check("plan: the Ronin hat is a helmet (the others hidden, no outfit touched)",
              Shown(ronin, "heroine_ronin_armor_rank_2") && ShownCount(ronin) == 1 &&
                  Hidden(ronin, "heroine_sakai_rank1_helmet") && !Find(ronin, "masako_costume"));
        const auto look = HerPlan(With(Row::Look, "guardian"), cfg);
        Check("plan: a look leaves the Ronin hat (a head piece now)", !Find(look, "heroine_ronin_armor_rank_2"));
        const auto mask = HerPlan(With(Row::Mask, "none"), cfg);
        Check("plan: mask none hides the 27 masks", static_cast<int>(mask.size()) == 27 && ShownCount(mask) == 0);
        const auto oni = HerPlan(With(Row::Mask, "oni_2"), cfg);
        Check("plan: Oni 2 shown over the hidden masks", Shown(oni, "oni_mask_02") && ShownCount(oni) == 1);
    }
    {
        // Every option of every row, alone: never a crossover piece, the face or a prop shown.
        bool clean = true;
        for (const Row r : rows6) {
            const Options o = HerOptions(r);
            for (int i = 0; i < o.count; ++i) {
                creator::Look l;
                l.pick[static_cast<int>(r)] = i;
                for (const creator::GroupWant& g : HerPlan(l, cfg)) {
                    const Group* grp = GroupOf(g.hash);
                    if (g.want == creator::Want::Show && grp &&
                        (grp->kind == Kind::Crossover || grp->kind == Kind::Face || grp->kind == Kind::Prop)) {
                        clean = false;
                    }
                }
            }
        }
        Check("plan: no option shows a crossover piece, the face or a prop", clean);
    }
    {
        // creator.txt `set` on her keys, and a group by its hash.
        creator::Config c;
        c.sets = HerSets("# her sets\nset look hunter reiko_raid #EDE61A457479B209 # a comment\n"
                         "set brows brows_2 JPF_EYEBROW_MISAWAYOKO\r\nset beard brows_3 jpf_eyebrow_chenlynn\n"
                         "set look own reiko_raid\nset look kitsune reiko_raid\nset sounds hunter x\nset helmet hidden x\n");
        Check("sets: her keys read (look, brows by both row words), the rest refused",
              c.sets.size() == 3 && c.sets[0].meshes == "reiko_raid #ede61a457479b209" && c.sets[1].row == Row::Beard &&
                  c.sets[1].meshes == "jpf_eyebrow_misawayoko" && c.sets[2].key == "brows_3");
        const auto p = HerPlan(With(Row::Look, "hunter"), c);
        const auto b = HerPlan(With(Row::Beard, "brows_2"), c);
        Check("plan: set brows brows_2 <group> on her", Shown(b, "jpf_eyebrow_misawayoko") && ShownCount(b) == 1);
        Check("plan: set look hunter <groups> on her", Shown(p, "reiko_raid") && Shown(p, "#EDE61A457479B209") &&
                                                           ShownCount(p) == 2 && Hidden(p, "reiko_costume_upper_body"));
        Check("plan: a malformed hash word is no group", heroine::detail::WordHash("#12") == 0 && heroine::detail::WordHash("#ZZZZZZZZZZZZZZZZ") == 0);
        Check("plan: a hash word in either case", heroine::detail::WordHash("#ede61a457479b209") == kHunterPieceHash);
    }

    // --- Her own view ------------------------------------------------------------------------------
    Check("body: heroine", BodyOf("heroine") == Body::Heroine && BodyOf("hero") == Body::Hero &&
                               BodyOf("") == Body::Hero && std::strcmp(BodyKey(Body::Heroine), "heroine") == 0);
    Check("rig: joint counts as Appearance.h", kHeroJoints == static_cast<int>(appearance::kJinJoints) &&
                                                   kHeroineJoints == static_cast<int>(appearance::kHeroineJoints));
    {
        // The head joint by role (Appearance.h kRoles "head": 18 on him, 16 on her).
        int jin = -1, her = -1, skullJin = -1, skullHer = -1;
        for (const appearance::Role& r : appearance::kRoles) {
            if (std::strcmp(r.what, "head") == 0) jin = r.jin, her = r.heroine;
            if (std::strcmp(r.what, "skull (c_head)") == 0) skullJin = r.jin, skullHer = r.heroine;
        }
        Check("head: the camera's joint as the role map", jin == kHeroHead.head && her == kHeroineHead.head);
        Check("head: the skull as the role map", skullJin == kHeroHead.skull && skullHer == kHeroineHead.skull);
    }
    Check("head: joint by rig", HeadJointOf(655) == 18 && HeadJointOf(658) == 16 && HeadJointOf(634) == -1);
    Check("head: her eyes 529/530, his 492/493", kHeroineHead.eyeL == 529 && kHeroineHead.eyeR == 530 &&
                                                     kHeroHead.eyeL == 492 && kHeroHead.eyeR == 493);
    Check("head: her block 15..530, his 17..493 (EyeAnchor.h)", kHeroineHead.blockFirst == 15 &&
                                                                     kHeroineHead.blockLast == 530 &&
                                                                     kHeroHead.blockFirst == 17 && kHeroHead.blockLast == 493);
    Check("eyes: from the head joint, his (4.00, 3.70), hers (2.96, 1.56)",
          Near(EyeFromHeadForward(kHeroHead), 4.00f) && Near(EyeFromHeadUp(kHeroHead), 3.70f) &&
              Near(EyeFromHeadForward(kHeroineHead), 2.96f) && Near(EyeFromHeadUp(kHeroineHead), 1.56f));
    Check("eyes: her offset -1.04 forward, -2.14 up against his", Near(kEyeDeltaForwardCm, -1.04f) && Near(kEyeDeltaUpCm, -2.14f));
    Check("eyes: in the world 1.08 back, 1.51 lower (the research's 'about 1 cm back, 1.5 lower')",
          Near(kEyeWorldDeltaForwardCm, -1.08f) && Near(kEyeWorldDeltaUpCm, -1.51f));
    Check("head: her head joint 0.63 higher", Near(kHeadJointDeltaUpCm, 0.63f) && Near(kHeadJointDeltaForwardCm, -0.04f));
    {
        const EyeOffset his = EyeOffsetFor(Body::Hero, EyeOffset{1.5f, 8.0f});
        const EyeOffset hers = EyeOffsetFor(Body::Heroine, EyeOffset{1.5f, 8.0f});
        Check("eyes: his offset unchanged", his.forwardCm == 1.5f && his.upCm == 8.0f);
        Check("eyes: hers moved by the delta", Near(hers.forwardCm, 0.46f) && Near(hers.upCm, 5.86f));
        Check("eyes: the auto calibration's eye height 167.5 on her", Near(EyeUpCmFor(Body::Heroine, 169.0f), 167.49f) &&
                                                                         EyeUpCmFor(Body::Hero, 169.0f) == 169.0f);
    }
    {
        // The head-hide list: 67 pieces, each a group of hers; exactly her face, brows, hair,
        // masks and head pieces and the crossover blindfolds; the parts by kind.
        Check("hide: 68 pieces", kHeadPieceCount == 68);
        std::set<std::string> listed;
        bool groups = true, parts = true;
        int face = 0, hair = 0, mask = 0, helmet = 0;
        for (const HeadPiece& p : kHeadPieces) {
            listed.insert(p.group);
            const Group* g = GroupNamed(p.group);
            groups = groups && g;
            if (!g) continue;
            switch (p.part) {
                case HidePart::Face: ++face; parts = parts && (g->kind == Kind::Face || g->kind == Kind::Brow); break;
                case HidePart::Hair: ++hair; parts = parts && g->kind == Kind::Hair; break;
                case HidePart::Mask: ++mask; parts = parts && g->kind == Kind::Mask; break;
                case HidePart::Helmet:
                    ++helmet;
                    parts = parts && (g->kind == Kind::Head || (g->kind == Kind::Crossover && Contains(p.group, "blindfold")));
                    break;
            }
        }
        Check("hide: pieces unique", static_cast<int>(listed.size()) == kHeadPieceCount);
        Check("hide: each a group of hers", groups);
        Check("hide: parts by kind", parts);
        Check("hide: 7 face, 12 hair, 27 masks, 22 helmets", face == 7 && hair == 12 && mask == 27 && helmet == 22);
        int headKinds = 0;
        bool covered = true;
        for (const Group& g : kGroups) {
            const bool head = g.kind == Kind::Face || g.kind == Kind::Brow || g.kind == Kind::Hair || g.kind == Kind::Mask ||
                              g.kind == Kind::Head;
            if (head) ++headKinds;
            if (head) covered = covered && listed.count(g.name);
            if (!head && g.kind != Kind::Crossover) covered = covered && !listed.count(g.name);
        }
        Check("hide: every head group of hers listed, nothing of her body", covered && headKinds == 66);
        Check("hide: by hash", HeadPieceOf(GroupHash("jpf_01_head")) && HeadPieceOf(GroupHash("jpf_01_head"))->part == HidePart::Face &&
                                   !HeadPieceOf(GroupHash("reiko_costume_upper_body")));
        // Why the list: the creator's name rule (HeadHideOf, made for his names) misses her face,
        // her brows, the hairband and the blindfolds; it agrees on every mask and every hair.
        int missed = 0;
        bool agrees = true;
        for (const HeadPiece& p : kHeadPieces) {
            const creator::HideAs as = creator::HeadHideOf(p.group);
            if (as == creator::HideAs::None) {
                ++missed;
                continue;
            }
            const bool same = (p.part == HidePart::Face && as == creator::HideAs::Face) ||
                              (p.part == HidePart::Hair && as == creator::HideAs::Hair) ||
                              (p.part == HidePart::Mask && as == creator::HideAs::Mask) ||
                              (p.part == HidePart::Helmet && as == creator::HideAs::Helmet);
            agrees = agrees && same;
        }
        std::printf("hide: his name rule misses %d of her %d head pieces\n", missed, kHeadPieceCount);
        // The head row's HeadHideOf names her face and brows since 2026-12-18 (this list was written
        // before that merge: 11 then); it still misses the hairband, the 3 blindfolds and the Ronin's
        // hat (named an armour).
        Check("hide: his name rule misses her hairband, blindfolds and the Ronin hat (5)", missed == 5);
        Check("hide: where his rule names one, it agrees", agrees);
    }

    // --- Her voice -------------------------------------------------------------------------------
    Check("voice: the Hunter's is yuna", std::strcmp(herovoice::kClassSpeakers[kSoundsHunter], "yuna") == 0 &&
                                             std::strcmp(creator::kSounds[kSoundsHunter].key, "hunter") == 0);
    Check("voice: defaults", DefaultSounds(Body::Heroine) == kSoundsHunter && DefaultSounds(Body::Hero) == kSoundsNone);
    Check("voice: becoming her with none gives the Hunter's",
          SoundsAfterBodyChange(Body::Hero, Body::Heroine, kSoundsNone) == kSoundsHunter);
    Check("voice: a class chosen stays", SoundsAfterBodyChange(Body::Hero, Body::Heroine, 3) == 3 &&
                                             SoundsAfterBodyChange(Body::Heroine, Body::Hero, kSoundsHunter) == kSoundsHunter);
    Check("voice: none chosen on her stays none", SoundsAfterBodyChange(Body::Heroine, Body::Heroine, kSoundsNone) == kSoundsNone);
    {
        // Each body its own look and voice (HeroineLooks.h MoveToBody, Saved::other).
        const auto set = [](creator::Look* l, Row r, const char* key) {
            const int at = creator::ClassOption(*l, r, key);
            l->pick[static_cast<int>(r)] = at;
            return at > 0;
        };
        creator::Saved s;
        s.current.want = "heroine";
        s.current.cls = "kagero";
        Check("bodies: his look set", set(&s.current, Row::Hair, "kitsune") && set(&s.current, Row::Look, "assassin") &&
                                          set(&s.current, Row::Mask, "kitsune") && set(&s.current, Row::Sounds, "assassin"));
        const creator::Look his = s.current;
        bool known = true;
        Check("bodies: the first time hers", MoveToBody(&s, Body::Heroine, true, &known) && !known && s.hasOther &&
                                                 s.other == his && s.current.body == "heroine");
        Check("bodies: the Hunter's voice over a class (the owner's rule)", s.current.at(Row::Sounds) == kSoundsHunter);
        Check("bodies: the class and its own set on her", s.current.cls == "kagero" &&
                                                              s.current.at(Row::Look) == HerOptionIndex(Row::Look, "samurai_ink"));
        Check("bodies: a hair she has not is the game's", s.current.at(Row::Hair) == 0);
        Check("bodies: the body chosen stays", s.current.want == "heroine");
        Check("bodies: the same body again does nothing", !MoveToBody(&s, Body::Heroine, true));
        Check("bodies: her look set", set(&s.current, Row::Hair, "hair_7") && set(&s.current, Row::Beard, "brows_6") &&
                                          set(&s.current, Row::Look, "samurai_blood"));
        const creator::Look hers = s.current;
        // Every start passed through his model once (bout 408, 19:10:15): both looks come back whole.
        Check("bodies: a start through his model brings his look back",
              MoveToBody(&s, Body::Hero, true, &known) && known && s.current == his);
        Check("bodies: and hers after it, hair and brows too",
              MoveToBody(&s, Body::Heroine, true, &known) && known && s.current == hers);
        // Through the file, current and slot.
        creator::SlotWritten(&s, "auto.sav");
        creator::Saved back;
        std::string error;
        int skipped = 0;
        Check("bodies: the file keeps both", creator::FromJson(creator::ToJson(s), &back, &error, &skipped) && skipped == 0 &&
                                                 back.current == hers && back.hasOther && back.other == his &&
                                                 back.slots.size() == 1 && creator::SameAs(back, back.slots[0]));
        Check("bodies: a slot unchanged writes nothing", !creator::SlotWritten(&back, "auto.sav"));
        creator::Saved fresh;
        Check("bodies: a slot read brings both", creator::SlotRead(&back, "auto.sav") == false &&
                                                     (fresh.slots = back.slots, creator::SlotRead(&fresh, "auto.sav")) &&
                                                     fresh.current == hers && fresh.hasOther && fresh.other == his);
        creator::Saved wrong;
        Check("bodies: an \"other\" of the same body is left out",
              creator::FromJson("{ \"version\": 1, \"current\": { \"body\": \"hero\", \"other\": { \"body\": \"hero\" } } }",
                                &wrong, &error, &skipped) && !wrong.hasOther && skipped == 1);
        // A voice picked on her stays hers; his stays his.
        s.current.pick[static_cast<int>(Row::Sounds)] = 3;
        MoveToBody(&s, Body::Hero, true);
        Check("bodies: his voice from before her", s.current.at(Row::Sounds) == 4);
        // A class picked on him meanwhile: her set follows it only where the old class had put it.
        creator::PickClass(&s.current, classes::Class::Yaiba, true);
        MoveToBody(&s, Body::Heroine, true);
        Check("bodies: a voice and a look of her own stay through a class change",
              s.current.cls == "yaiba" && s.current.at(Row::Sounds) == 3 &&
                  s.current.at(Row::Look) == HerOptionIndex(Row::Look, "samurai_blood"));
        creator::PickClass(&s.current, classes::Class::Raika, true);
        Check("bodies: a class picked on her keeps a woman's voice", FemaleVoice(s.current.at(Row::Sounds)));
        creator::PickClass(&s.current, classes::Class::Yaiba, true);
        Check("bodies: Yaiba on her too (bout 407 gave the Samurai's)", FemaleVoice(s.current.at(Row::Sounds)));
        MoveToBody(&s, Body::Hero, true);
        creator::PickClass(&s.current, classes::Class::Kannagi, true);
        MoveToBody(&s, Body::Heroine, true);
        Check("bodies: the class's set follows the class", s.current.at(Row::Look) == HerOptionIndex(Row::Look, "guardian"));
        // A save from before: only hers, the Hunter's voice it was given.
        creator::Saved old;
        old.current.body = "heroine";
        old.current.pick[static_cast<int>(Row::Sounds)] = kSoundsHunter;
        creator::Saved oldClass = old;
        oldClass.current.cls = "yaiba";
        MoveToBody(&old, Body::Hero, true);
        MoveToBody(&oldClass, Body::Hero, true);
        Check("bodies: an old save's Man is not left with her voice",
              old.current.at(Row::Sounds) == kSoundsNone &&
                  oldClass.current.at(Row::Sounds) == creator::ClassOption(oldClass.current, Row::Sounds, "samurai"));
    }
    {
        bool all = true;
        for (int i = 0; i < herovoice::kClassCount; ++i) all = all && Offered(Body::Heroine, i) && Offered(Body::Hero, i);
        Check("voice: every class offered on both bodies", all && !Offered(Body::Heroine, 5) && !Offered(Body::Heroine, -1));
        Check("voice: the female class voice is the Hunter's only", FemaleVoice(2) && !FemaleVoice(1) && !FemaleVoice(3) &&
                                                                       !FemaleVoice(4) && !FemaleVoice(0));
    }
    Check("probe: the word", ProbeAsked("masako_probe") && ProbeAsked("sounds on\n  MASAKO_PROBE  # log her lines\r\n") &&
                                 !ProbeAsked("# masako_probe\n") && !ProbeAsked("masako_probe_x") && !ProbeAsked(""));
    Check("probe: 17 effort lines, 9 answered by the Hunter's voice", kEffortLineCount == 17 && kYunaAnswered == 9);
    Check("probe: masako's hash", kMasakoHash == herovoice::NameHash("masako"));
    Check("probe: lines by hash", EffortLineOf(herovoice::NameHash("b_exert_death")) == 6 &&
                                      EffortLineOf(herovoice::NameHash("b_exert_combat_kill")) == 11 &&
                                      EffortLineOf(herovoice::NameHash("b_combat_taunt")) == -1);
    {
        MasakoProbe probe;
        const std::string first = probe.Note(0, true);
        std::printf("%s\n", first.c_str());
        Check("probe: a line logged once", !first.empty() && Contains(first, "b_exert_combat_damage~masako: FOUND") &&
                                               probe.Note(0, false).empty() && !probe.Wants(0) && probe.Wants(1));
        Check("probe: no % in a log line (logged with %s)", first.find('%') == std::string::npos);
        Check("probe: not done after one", !probe.Done() && Contains(probe.Summary(), "not every line asked yet"));
        for (int i = 1; i < kEffortLineCount; ++i) probe.Note(i, i < 5);
        std::printf("%s\n", probe.Summary().c_str());
        Check("probe: 5 of 17, not offered", probe.Done() && probe.Found() == 5 && Contains(probe.Summary(), "not offered"));
        MasakoProbe rich;
        for (int i = 0; i < kEffortLineCount; ++i) rich.Note(i, i < 10);
        Check("probe: 10 of 17, offered", Contains(rich.Summary(), "Masako can be offered"));
        Check("probe: out of range", probe.Note(-1, true).empty() && probe.Note(kEffortLineCount, true).empty());
    }
    // The probe's answer is hers only when the found file's speaker is masako (the resolver's
    // one-speaker fallback answers a line only the hero has with his file).
    Check("probe: her file", MasakoFile("b_exert_combat_damage~masako+01") && MasakoFile("b_exert_death~masako"));
    Check("probe: not hers", !MasakoFile("b_exert_combat_kill~hero+02") && !MasakoFile("b_exert_x~masakox+01") &&
                                 !MasakoFile("masako") && !MasakoFile("") && !MasakoFile("b_exert_x~yuna+01"));

    // --- The wiring (docs/FEMALE-SAMURAI.md 7.4): her sets tagged, the body change ----------------
    {
        const std::vector<creator::MeshSet> sets = HerSets("set look hunter reiko_raid\n");
        Check("wire: her sets are tagged hers (his MeshesOf skips them)", sets.size() == 1 && sets[0].her);
        creator::Config c;
        c.sets = sets;
        Check("wire: his look 'hunter' keeps its own meshes",
              creator::MeshesOf(Row::Look, creator::OptionIndex(Row::Look, "hunter"), c) ==
                  creator::kLooks[creator::OptionIndex(Row::Look, "hunter")].meshes);
        Check("wire: her look 'hunter' takes the set", HerMeshesOf(Row::Look, HerOptionIndex(Row::Look, "hunter"), c) ==
                                                           "reiko_raid");
        creator::Config his;
        creator::MeshSet s;
        s.row = Row::Look;
        s.key = "hunter";
        s.meshes = "hero_archer_armor_rank1";
        his.sets.push_back(s);
        Check("wire: his set is not hers", HerMeshesOf(Row::Look, HerOptionIndex(Row::Look, "hunter"), his) ==
                                                kLooks[HerOptionIndex(Row::Look, "hunter")].meshes);
    }
    {
        creator::Look l;  // his body
        l.pick[static_cast<int>(Row::Hair)] = creator::OptionIndex(Row::Hair, "ronin");
        l.pick[static_cast<int>(Row::Mask)] = creator::OptionIndex(Row::Mask, "oni_3");
        l.pick[static_cast<int>(Row::Helmet)] = creator::OptionIndex(Row::Helmet, "hidden");
        l.pick[static_cast<int>(Row::Look)] = creator::OptionIndex(Row::Look, "samurai_ink");
        l.pick[static_cast<int>(Row::Band)] = creator::OptionIndex(Row::Band, "band_2");
        creator::Look same = l;
        Check("change: to the same body, nothing", !ChangeBody(&same, Body::Hero) && same == l);
        creator::Look her = l;
        Check("change: to hers", ChangeBody(&her, Body::Heroine) && her.body == "heroine");
        Check("change: a mask keeps its key", her.at(Row::Mask) == HerOptionIndex(Row::Mask, "oni_3") &&
                                                  her.at(Row::Mask) > 0);
        Check("change: helmet hidden stays hidden", her.at(Row::Helmet) == HerOptionIndex(Row::Helmet, "hidden") &&
                                                        her.at(Row::Helmet) == 1);
        Check("change: a key she shares stays (Samurai Ink)", her.at(Row::Look) == HerOptionIndex(Row::Look, "samurai_ink"));
        Check("change: a key she has not is the game's (his Ronin hair, his band)",
              her.at(Row::Hair) == 0 && her.at(Row::Band) == 0);
        Check("change: none becomes the Hunter's voice on her", her.at(Row::Sounds) == kSoundsHunter);
        creator::Look back = her;
        Check("change: back to his", ChangeBody(&back, Body::Hero) && back.body == "hero" &&
                                         back.at(Row::Mask) == creator::OptionIndex(Row::Mask, "oni_3") &&
                                         back.at(Row::Helmet) == 1 && back.at(Row::Hair) == 0);
        Check("change: the voice stays the Hunter's going back (a choice now)", back.at(Row::Sounds) == kSoundsHunter);
        creator::Look classy = l;
        classy.pick[static_cast<int>(Row::Sounds)] = 3;
        ChangeBody(&classy, Body::Heroine);
        Check("change: a class chosen stays", classy.at(Row::Sounds) == 3);
        // The head row's retired her rows carried to her own rows by their group.
        creator::Look old;
        old.pick[static_cast<int>(Row::HerHair)] = creator::OptionIndex(Row::HerHair, "tomoe");
        old.pick[static_cast<int>(Row::Brow)] = creator::OptionIndex(Row::Brow, "brow_4");
        ChangeBody(&old, Body::Heroine);
        Check("change: the retired her_hair tomoe is her Hair 7", old.at(Row::Hair) == HerOptionIndex(Row::Hair, "hair_7") &&
                                                                     old.at(Row::HerHair) == 0);
        Check("change: the retired brow 4 is her Brows 4", old.at(Row::Beard) == HerOptionIndex(Row::Beard, "brows_4") &&
                                                               old.at(Row::Brow) == 0);
    }
    Check("calibration: the eye's drop over the shoulders 1.51 less on her",
          Near(EyeUpCmFor(Body::Heroine, 169.0f) - 169.0f, -1.51f) && EyeUpCmFor(Body::Hero, 169.0f) - 169.0f == 0.0f);

    for (int i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--install") == 0) RunInstall(argv[i + 1]);
    }

    std::printf("heroine_data_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
