#include "game/DeadSamuraiGame.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "common/Log.h"
#include "feature/Feature.h"
#include "game/ClassBank.h"
#include "game/DeadSamurai.h"
#include "game/ChiHomuraGame.h"
#include "game/EffectCatalogue.h"
#include "game/FallenRagdoll.h"
#include "game/GroundRay.h"
#include "game/HeroBody.h"
#include "game/HeroBodyIndex.h"
#include "game/ItemModel.h"
#include "game/ItemModelIndex.h"
#include "game/ItemModelLoad.h"
#include "game/SpiritCreator.h"
#include "game/SpiritGame.h"
#include "render/MeshOcclusion.h"

namespace tsv::deadsamurai {
namespace {

namespace im = tsv::itemmodel;

constexpr const char* kName = "dead samurai";
constexpr uintptr_t kFeet = 0x180;          // Jin's feet, the world (cm): DeathProbe.h kPlace
constexpr uint64_t kSeenFreshMs = 1000;     // his feet read this recently
constexpr uint64_t kGroundWaitMs = 3000;    // no ray this long after the ask: his feet's height
constexpr uint64_t kPlaceGiveUpMs = 20000;  // his feet not read this long: given up
constexpr uint64_t kLayWaitMs = 30000;      // a blade not laid this long after its ask: given up
constexpr uint64_t kCensusMs = 10000;
constexpr float kDefaultHalfCm = 95.0f;     // half the body's length until its mesh is read

const char* BladeName(int which) { return which == kKatana ? "the katana" : "the tanto"; }

std::mutex g_mu;
// The words (Configure).
bool g_body = false;
int g_pose = 0;
bool g_weapons = false;
int g_distance = 260;
bool g_ragdoll = true;
bool g_test = false;  // spirit_creator.txt `test`: laid again at every respawn (OnRespawn)
std::wstring g_dir;
// The mesh: the pose loaded or loading (-1: none), whether the painter has its vertices.
int g_meshPose = -1;
bool g_meshBusy = false;
bool g_meshReady = false;
float g_half = kDefaultHalfCm;
float g_radius = 2.0f * kDefaultHalfCm;  // the farthest vertex from its origin, its ground shade's included
const char* g_path = "";                 // what laid it (the log: the spirit start, or TEST)
// The place.
bool g_wantPlace = false;
uint64_t g_wantedAt = 0;
bool g_bladesWanted = false;  // asked once the place is known
bool g_bladesAsked = false;   // the blades' asks made (their places taken from the layout then)
Layout g_layout;
uint32_t g_placeGen = 0;      // each place chosen, and each reset, a new one
// The blades' asks.
struct Ask {
    bool has = false;
    float m[16] = {};
    uint64_t at = 0;
};
Ask g_lay[2];
// The census (Placed).
uint64_t g_censusAt = 0;
int g_shown = 0;
int g_far = 0;        // images it was left out of: beyond kMostShownCm
int g_outOfView = 0;  // and out of their view
float g_nearest = 1.0e30f;
// A respawn (spirit::OnDeath, the game's thread), handled on the control thread (Tick).
std::atomic<bool> g_respawned{false};

// The ground around the chosen place for the ragdoll (FallenRagdoll.h): a grid of rays straight down, a few
// each camera update (g_mu), handed to the worker that reads Jin's model.
constexpr int kFieldRaysAnUpdate = 12;
constexpr float kFieldAboveCm = 120.0f, kFieldBelowCm = 160.0f;  // from over and under the place's ground
constexpr uint64_t kFieldWaitMs = 10000;  // the worker waits this long for it, then lays the body out
struct FieldState {
    bool asked = false;  // rays wanted for the place of `gen`
    bool done = false;   // the grid complete (`ok`), or given up
    bool ok = false;
    uint32_t gen = 0;
    int next = 0;        // the next ray
    int answered = 0;
    float slope = 0.0f;
    const char* why = "";
    fallen::Field field;
};
FieldState g_field;
std::atomic<bool> g_wantField{false};

// Jin's feet and the gaze, from the game's thread while a place is wanted.
std::atomic<bool> g_wantGround{false};
std::mutex g_seenMu;
float g_feetSeen[3] = {};
float g_gazeSeen = 0.0f;
uint64_t g_seenAt = 0;

// Stage C (HeroBody.h): Jin's own look, read once the moment asks (his shown groups, from the game's
// thread: reads only), else the default look after kLookWaitMs.
constexpr uint64_t kLookWaitMs = 3000;
// The beat after Rise (DeadSamurai.h WakeTongues): when the wake began (0: none; g_mu), and the game's
// spawn-in sound at the body, asked of the game's thread.
uint64_t g_beatAt = 0;
std::atomic<bool> g_beatSound{false};
constexpr const char* kBeatSound = "fx_legends_player_spawn_in";
constexpr int kMostTrianglesAMesh = 25000;
std::atomic<bool> g_lookWanted{false};
uint64_t g_lookAskedAt = 0;  // g_mu
// The fallen samurai (`body jin`, the default): Jin's default body in the prologue's broken samurai
// armour, arrows in it (the owner, 2026-12-18). `body own` reads what the samurai wears instead, and
// falls back to this when that cannot be read. The shoulder is the hanging one (`_anim`): the other
// stands out sideways in this pose (checked in a mock-up from the install). No arrows: they go through
// him, so lying down they reach 85 cm under him and lift the body off the ground (hero_body_selftest).
// His bare forearms (`hero_body_*_lower_arm`): the broken shirt's sleeves end at the elbow and the hands
// mesh starts at the wrist, so without them a hand lay apart from its arm (seen in the ragdoll's mock-up).
const char* const kDefaultLook[] = {
    "hero_head", "hero_hair_beard", "hero_hair_sakai_rank1", "hero_body_hands",
    "hero_samurai_armor_broken", "hero_samurai_armor_broken_rank_1_shirt",
    "hero_samurai_armor_broken_shoulder_anim",
    "hero_samurai_armor_footwear_all_ranks", "hero_body_l_lower_arm", "hero_body_r_lower_arm"};
bool OwnLook(int pose) { return std::strcmp(spiritcreator::kPoses[pose].word, "own") == 0; }

bool ReadFeet(uintptr_t jin, float out[3]) {
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(jin + kFeet), 3 * sizeof(float));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return std::isfinite(out[0]) && std::isfinite(out[1]) && std::isfinite(out[2]);
}

bool Seen(float feet[3], float* gaze, uint64_t now) {
    std::lock_guard lock(g_seenMu);
    if (!g_seenAt || now < g_seenAt || now - g_seenAt > kSeenFreshMs) return false;
    std::memcpy(feet, g_feetSeen, sizeof(g_feetSeen));
    *gaze = g_gazeSeen;
    return true;
}

// The blades asked, from the layout (g_mu held).
void AskBladesLocked(uint64_t now) {
    g_bladesWanted = false;
    g_bladesAsked = true;
    for (int w = 0; w < 2; ++w) {
        g_lay[w].has = true;
        std::memcpy(g_lay[w].m, w == kKatana ? g_layout.katana : g_layout.tanto, sizeof(g_lay[w].m));
        g_lay[w].at = now ? now : 1;
    }
    Log("%s: the katana and the tanto are asked to lie beside the body (dropped from %.0f cm above the ground "
        "there; each waits for its blade on the belt, up to %.0f s)",
        kName, kWeaponDropCm, kLayWaitMs / 1000.0);
}

// The place chosen (g_mu held). `rays`: the camera's thread casts (the ragdoll's ground is asked there).
void CommitLocked(const Layout& l, uint64_t now, bool rays) {
    g_layout = l;
    g_wantPlace = false;
    g_wantGround.store(false, std::memory_order_relaxed);
    ++g_placeGen;
    g_field = FieldState{};
    g_field.gen = g_placeGen;
    if (g_body && g_ragdoll && spiritcreator::kPoses[g_pose].mesh == nullptr) {
        if (rays) {
            g_field.asked = true;
            g_field.field = fallen::GameGrid();
            g_wantField.store(true, std::memory_order_relaxed);
        } else {
            g_field.done = true;
            g_field.why = "no ray answered on the camera's thread";
        }
    }
    if (g_bladesWanted) AskBladesLocked(now);
}

// --- The mesh (a worker at the lowest priority) ---------------------------------------------------------

classbank::FileRead OpenFile(const std::wstring& dir, const std::string& name) {
    std::wstring path = dir + L"cache_pc\\psarc\\";
    for (const char c : name) path += static_cast<wchar_t>(c);
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        Log("%s: %s could not be opened (error %lu)", kName, name.c_str(), GetLastError());
        return classbank::FileRead();
    }
    // Closed when the last reader goes (the worker's archives, at its end).
    std::shared_ptr<void> handle(h, [](void* p) { CloseHandle(p); });
    return [handle](uint64_t offset, void* dst, size_t n) {
        uint8_t* p = static_cast<uint8_t*>(dst);
        while (n) {
            OVERLAPPED o{};
            o.Offset = static_cast<DWORD>(offset & 0xFFFFFFFFu);
            o.OffsetHigh = static_cast<DWORD>(offset >> 32);
            const DWORD want = n > (1u << 30) ? (1u << 30) : static_cast<DWORD>(n);
            DWORD got = 0;
            if (!ReadFile(handle.get(), p, want, &got, &o) || got == 0) return false;
            p += got;
            n -= got;
            offset += got;
        }
        return true;
    };
}

// The body's light baked once (render/MeshOcclusion.h): each vertex's share of the sky and its bent normal
// against itself and `ground`, and its shade on that ground (first among the parts: the body is drawn over
// it). Logged; on a failure the body is drawn unbaked, as before.
void BakeLight(std::vector<gm::Vertex>* vertices, const meshocclusion::Ground& ground, std::vector<gm::Vertex>* shade,
               float* radius) {
    const uint64_t t0 = GetTickCount64();
    meshocclusion::Stats st;
    const bool ok = meshocclusion::Bake(vertices, ground, shade, &st);
    float most = 0.0f;
    for (const auto* list : {vertices, shade}) {
        if (!list) continue;
        for (const gm::Vertex& v : *list) most = std::max(most, std::sqrt(v.p[0] * v.p[0] + v.p[1] * v.p[1] + v.p[2] * v.p[2]));
    }
    *radius = most + 10.0f;
    if (ok) {
        Log("%s: its light baked in %llu ms (render/MeshOcclusion.h): %d vertices each %d rays of %.0f cm through a %d x "
            "%d x %d grid of %.0f cm, the sky's share %.0f%% on average, %.0f%% of them in deep shade; its shade on the "
            "ground %d vertices (darkest %.0f%%); lit by the sun only within each point's open cone, two-sided",
            kName, static_cast<unsigned long long>(GetTickCount64() - t0), st.unique, meshocclusion::kRays,
            meshocclusion::kReachCm, st.cells[0], st.cells[1], st.cells[2], meshocclusion::kCellCm, st.meanOpen * 100.0f,
            st.deepShare * 100.0f, st.shadeVertices, st.shadeMost * 100.0f);
    } else {
        Log("%s: its light NOT baked (%s): drawn lit by the sun and the image alone, one-sided", kName, st.why);
    }
}

void LoadMesh(std::wstring dir, int pose) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
    const uint64_t start = GetTickCount64();
    const char* mesh = spiritcreator::kPoses[pose].mesh;
    const im::index::Mesh* found = nullptr;
    for (int i = 0; i < im::index::kMeshCount; ++i) {
        if (std::strcmp(im::index::kMeshes[i].name, mesh) == 0) found = &im::index::kMeshes[i];
    }
    bool ok = false;
    const char* why = "it is not in the mod's index (game/ItemModelIndex.h)";
    BodyInfo info;
    std::vector<gadgetmesh::Vertex> vertices;
    im::Loaded loaded;
    if (found) {
        im::Archives archives([dir](const std::string& name) { return OpenFile(dir, name); });
        im::Model model;
        std::vector<uint32_t> ends;
        why = "";
        ok = im::LoadIndexed(*found, &archives, &model, &loaded, &why, kMostTriangles, &ends);
        if (ok && !BuildBody(model, ends, &vertices, &info)) {
            ok = false;
            why = "its triangles could not be made into the painter's (too many?)";
        }
        if (ok) {
            // Laid on the flat ground of its place: its lowest point kSinkCm under it.
            std::vector<gm::Vertex> shade;
            float radius = 0.0f;
            BakeLight(&vertices, [](float, float) { return kSinkCm; }, &shade, &radius);
            vertices.insert(vertices.begin(), shade.begin(), shade.end());
            std::lock_guard lock(g_mu);
            g_radius = radius;
        }
        if (ok && !gadgetmesh::SetRuntimeShape(gadgetmesh::kDeadBody, vertices)) {
            ok = false;
            why = "the painter refused its vertices";
        }
    }
    const uint64_t ms = GetTickCount64() - start;
    if (ok) {
        Log("%s: %s read from the install in %llu ms: detail class %d, %d part(s), %d triangles (%.1f MB on the GPU "
            "once shown), box %.0f x %.0f x %.0f cm%s; drawn by the mod, both eyes, lit by the scene, no collision",
            kName, mesh, static_cast<unsigned long long>(ms), loaded.cls, loaded.parts, info.triangles,
            vertices.size() * sizeof(gadgetmesh::Vertex) / 1048576.0, info.length, info.width, info.height,
            info.turned ? " (turned a quarter: its length along X)" : "");
    } else {
        Log("%s: FAILED: %s NOT read from the install (%s): no body is drawn", kName, mesh, why);
    }
    std::lock_guard lock(g_mu);
    g_meshBusy = false;
    g_meshReady = ok;
    if (ok && info.length > 10.0f) g_half = 0.5f * info.length;
}


// --- Jin's own look (stage C) ---------------------------------------------------------------------------

// A game read, guarded (the game's thread: Jin's model, read fresh at the capture).
bool ReadGame(uintptr_t at, void* out, size_t n) {
    if (at < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(at), n);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}
template <typename T>
T GetGame(uintptr_t at, T fallback) {
    T v{};
    return ReadGame(at, &v, sizeof(T)) ? v : fallback;
}

// The meshes of the index by their group's name hash ("<mesh>_grp", and without "hero_" as the game
// names some: SamuraiCreator.h kHeroMeshes).
const std::unordered_map<uint64_t, int>& GroupNames() {
    static const std::unordered_map<uint64_t, int> map = [] {
        std::unordered_map<uint64_t, int> m;
        for (int i = 0; i < herobody::index::kMeshCount; ++i) {
            const std::string name = herobody::index::kMeshes[i].name;
            m.emplace(herobody::NameHash(name + "_grp"), i);
            if (name.rfind("hero_", 0) == 0) m.emplace(herobody::NameHash(name.substr(5) + "_grp"), i);
        }
        return m;
    }();
    return map;
}

// Jin's shown groups that are meshes of the index (AppearanceGame.cpp's reading: [pawn+0x28] his model
// data, its rig [def+0x190] -> [+0x18], count +0x18 (655: the grown Jin); the groups [def+0x90], count
// [def+0x98], 0x40 bytes each, then a sorted {hash, group} index; a group's bit u16 +0xC in the removed
// bits [pawn+0x4F0]; another model at [pawn+0x580]). False (`why`) when it is not Jin's own model.
bool ReadLook(uintptr_t pawn, std::vector<std::string>* names, const char** why) {
    names->clear();
    const uintptr_t def = GetGame<uintptr_t>(pawn + 0x28, 0);
    const uintptr_t rig = GetGame<uintptr_t>(GetGame<uintptr_t>(def + 0x190, 0) + 0x18, 0);
    const int32_t joints = GetGame<int32_t>(rig + 0x18, -1);
    if (!def || joints != 655) return (*why = "the model is not the grown Jin's (655 joints)", false);
    if (GetGame<uintptr_t>(pawn + 0x580, 0)) return (*why = "another model is on him", false);
    const uintptr_t groups = GetGame<uintptr_t>(def + 0x90, 0);
    const int32_t n = GetGame<int32_t>(def + 0x98, -1);
    if (!groups || n <= 0 || n > 8192) return (*why = "his model's groups were not read", false);
    const uintptr_t bits = GetGame<uintptr_t>(pawn + 0x4F0, 0);
    const uintptr_t index = groups + static_cast<uintptr_t>(n) * 0x40;
    const auto& known = GroupNames();
    std::vector<bool> taken(herobody::index::kMeshCount, false);
    for (int32_t k = 0; k < n; ++k) {
        uint64_t entry[2] = {};
        if (!ReadGame(index + static_cast<uintptr_t>(k) * 16, entry, sizeof(entry))) return (*why = "a group could not be read", false);
        auto it = known.find(entry[0]);
        if (it == known.end() || taken[it->second] || entry[1] < 0x10000) continue;
        const uint16_t bit = GetGame<uint16_t>(entry[1] + 0xC, 0xFFFF);
        bool removed = false;
        if (bit != 0xFFFF && bits) removed = (GetGame<uint64_t>(bits + (bit >> 6) * 8, 0) >> (bit & 63)) & 1;
        if (removed) continue;
        taken[it->second] = true;
        names->push_back(herobody::index::kMeshes[it->second].name);
    }
    if (names->empty()) return (*why = "no shown group is a mesh of the index", false);
    return true;
}

const herobody::index::Texture* FindTexture(uint64_t hash) {
    int lo = 0, hi = herobody::index::kTextureCount;
    while (lo < hi) {
        const int mid = lo + (hi - lo) / 2;
        if (herobody::index::kTextures[mid].hash < hash) lo = mid + 1;
        else hi = mid;
    }
    return lo < herobody::index::kTextureCount && herobody::index::kTextures[lo].hash == hash
               ? &herobody::index::kTextures[lo]
               : nullptr;
}

// One entry of an archive, whole (or its first `most` bytes).
bool ReadEntry(im::Archives* archives, const char* archive, const uint8_t md5[16], uint32_t size,
               std::vector<uint8_t>* out, const char** why, size_t most = SIZE_MAX) {
    classbank::Dsar* d = archives->Get(archive, why);
    if (!d) return false;
    auto read = [d](uint64_t off, uint8_t* dst, size_t n) { return d->Read(off, dst, n); };
    classbank::Entry e;
    if (!classbank::FindEntry(read, md5, &e, why)) return false;
    if (e.size != size) return (*why = "its size is not the index's (the install changed?)", false);
    out->resize(static_cast<size_t>(std::min<uint64_t>(e.size, most)));
    if (!d->Read(e.offset, out->data(), out->size())) return (*why = "its bytes are not readable", false);
    return true;
}

void LoadJin(std::wstring dir, std::vector<std::string> names, std::string source) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
    const uint64_t start = GetTickCount64();
    im::Archives archives([dir](const std::string& name) { return OpenFile(dir, name); });
    const char* why = "";
    std::vector<uint8_t> package;
    herobody::Package pkg;
    bool ok = ReadEntry(&archives, herobody::index::kPackageArchive, herobody::index::kPackageMd5,
                        herobody::index::kPackageSize, &package, &why) &&
              herobody::ParsePackage(package.data(), package.size(),
                                     [](uint64_t h) { return FindTexture(h) != nullptr; }, &pkg, &why);
    if (!ok) {
        Log("%s: FAILED: Jin's model (/hero.xpps) NOT read from the install (%s): no body is drawn", kName, why);
        std::lock_guard lock(g_mu);
        g_meshBusy = false;
        g_meshReady = false;
        return;
    }
    package.clear();
    package.shrink_to_fit();
    const std::vector<herobody::M4> rest = herobody::RestPose(pkg.joints);
    const std::vector<herobody::M4> pose = herobody::DeadPose(pkg.joints, rest);
    std::vector<herobody::M4> skin(rest.size());
    for (size_t j = 0; j < rest.size(); ++j) skin[j] = herobody::Mul(pose[j], herobody::Inverse(rest[j]));
    // The meshes' bytes first (skinned once the pose is known).
    std::vector<std::vector<uint8_t>> bytes(names.size());
    std::string missing;
    for (size_t k = 0; k < names.size(); ++k) {
        const herobody::index::File* f = nullptr;
        for (int i = 0; i < herobody::index::kMeshCount; ++i) {
            if (names[k] == herobody::index::kMeshes[i].name) f = &herobody::index::kMeshes[i];
        }
        const char* mwhy = "not in the index";
        if (!f || !ReadEntry(&archives, "gapack_meshes.psarc", f->md5, f->size, &bytes[k], &mwhy)) {
            bytes[k].clear();
            missing += (missing.empty() ? "" : ", ") + names[k] + " (" + mwhy + ")";
        }
    }
    // The ragdoll (FallenRagdoll.h): the ground around the place from the camera's rays, then the fall.
    const uint64_t waitFrom = GetTickCount64();
    FieldState field;
    Layout place;
    bool ragdoll = false;
    {
        std::lock_guard lock(g_mu);
        ragdoll = g_ragdoll;
    }
    while (ragdoll) {
        {
            std::lock_guard lock(g_mu);
            if (g_field.done) {
                field = g_field;
                place = g_layout;
                break;
            }
        }
        if (GetTickCount64() - waitFrom > kFieldWaitMs) {
            field.why = "the ground's rays did not come in 10 s";
            break;
        }
        Sleep(50);
    }
    fallen::Result settled;
    const char* notSettled = !ragdoll ? "ragdoll off in spirit_creator.txt" : field.why;
    double settleMs = 0.0;
    if (ragdoll && field.done && field.ok && place.known) {
        const uint64_t t0 = GetTickCount64();
        // Each place its own fall: the seed from where it lies.
        const uint32_t seed = static_cast<uint32_t>(static_cast<int32_t>(place.origin[0]) * 73856093) ^
                              static_cast<uint32_t>(static_cast<int32_t>(place.origin[1]) * 19349663);
        if (fallen::Settle(pkg.joints, rest, pose, field.field, seed, &settled)) {
            skin = fallen::ForSkinMesh(settled.skin);
        } else {
            notSettled = settled.why;
        }
        settleMs = static_cast<double>(GetTickCount64() - t0);
    }
    std::vector<herobody::Part> parts;
    std::vector<bool> cut;
    int meshesRead = 0, unskinned = 0, cloth = 0;
    for (size_t k = 0; k < names.size(); ++k) {
        if (bytes[k].empty()) continue;
        herobody::MeshInfo info;
        const char* mwhy = "";
        const size_t before = parts.size();
        if (herobody::SkinMesh(bytes[k].data(), bytes[k].size(), pkg, skin, kMostTrianglesAMesh, &parts, &info, &mwhy,
                               &rest)) {
            ++meshesRead;
            unskinned += info.unskinned;
            cloth += info.cloth;
            const bool hair = names[k].find("hair") != std::string::npos || names[k].find("beard") != std::string::npos;
            cut.resize(parts.size(), hair);
        } else {
            parts.resize(before);
            missing += (missing.empty() ? "" : ", ") + names[k] + " (" + mwhy + ")";
        }
        bytes[k].clear();
        bytes[k].shrink_to_fit();
    }
    float extent[3] = {};
    bool turned = false;
    float shift = 0.0f, under = 0.0f;
    if (settled.ok) {
        // In the place's own frame already: set on the ground the rays found.
        fallen::OnGround(&parts, field.field, 2.0f, &shift, &under, extent);
        Log("%s: ragdoll settled in %d steps (%.0f ms): on its %s, hips at %.0f cm over the ground, ground from %d rays "
            "(slope %.0f deg)%s; the mesh moved %+.1f cm onto it, %.1f%% of it more than 3 cm under (straps and plates)",
            kName, settled.steps, settleMs, fallen::LyingName(settled.lying), settled.hipsAbove, field.answered,
            field.slope, settled.tries > 1 ? " (fallen again with another seed)" : "", shift, under * 100.0f);
    } else {
        herobody::Centre(&parts, extent, &turned);
        Log("%s: ragdoll NOT settled (%s): the laid-out pose", kName, notSettled && *notSettled ? notSettled : "?");
    }
    // Its light, baked once against itself and the ground it lies on (render/MeshOcclusion.h): all parts
    // together (an arm shades the chest), then handed back part by part.
    std::vector<gm::Vertex> shade;
    float radius = 2.0f * kDefaultHalfCm;
    {
        std::vector<gm::Vertex> all;
        for (const herobody::Part& p : parts) all.insert(all.end(), p.vertices.begin(), p.vertices.end());
        const fallen::Field ground = field.field;
        const bool onField = settled.ok;
        BakeLight(&all,
                  onField ? meshocclusion::Ground([ground](float x, float y) { return ground.At(x, y); })
                          : meshocclusion::Ground([](float, float) { return kSinkCm; }),
                  &shade, &radius);
        size_t at = 0;
        for (herobody::Part& p : parts) {
            for (gm::Vertex& v : p.vertices) v = all[at++];
        }
    }
    // The textures, each once, in the order the parts first name them.
    gm::RuntimeModel model;
    std::unordered_map<uint64_t, int> textureOf;
    int texturesWanted = 0;
    std::string badTextures;
    uint64_t textureBytes = 0;
    for (const herobody::Part& p : parts) {
        if (!p.colour || textureOf.count(p.colour)) continue;
        ++texturesWanted;
        textureOf[p.colour] = gm::kNoTexture;
        if (static_cast<int>(model.textures.size()) >= gm::kMostRuntimeTextures) continue;
        const herobody::index::Texture* t = FindTexture(p.colour);
        const char* twhy = "not in the index";
        std::vector<uint8_t> bytes;
        herobody::Texture tex;
        if (t && ReadEntry(&archives, herobody::index::kArchives[t->archive], t->md5, t->size, &bytes, &twhy) &&
            herobody::ParseTexture(bytes.data(), bytes.size(), bytes.size(), &tex, &twhy)) {
            gm::RuntimeTexture rt;
            rt.dxgi = tex.dxgi;
            rt.blockBytes = tex.blockBytes;
            rt.width = tex.width;
            rt.height = tex.height;
            rt.levels = tex.levels;
            rt.data.assign(bytes.begin() + static_cast<std::ptrdiff_t>(tex.start),
                           bytes.begin() + static_cast<std::ptrdiff_t>(tex.start + tex.bytes));
            textureBytes += rt.data.size();
            textureOf[p.colour] = static_cast<int>(model.textures.size());
            model.textures.push_back(std::move(rt));
        } else if (badTextures.size() < 300) {
            badTextures += std::string(badTextures.empty() ? "" : "; ") + twhy;
        }
    }
    int triangles = 0;
    // The parts in the order they are drawn: his shade on the ground first (he is drawn over it), then the
    // solid parts, the cut-out ones (hair, beard) last: a texel of theirs cut away still writes the meshes'
    // own depth, so drawn first it hid the head under it (the game's image showed through the hair).
    if (!shade.empty()) {
        gm::Part part;
        part.first = 0;
        part.count = static_cast<uint32_t>(shade.size());
        model.vertices = shade;
        model.parts.push_back(part);
    }
    for (int pass = 0; pass < 2; ++pass) {
        for (size_t k = 0; k < parts.size(); ++k) {
            gm::Part part;
            part.texture = parts[k].colour ? textureOf[parts[k].colour] : gm::kNoTexture;
            part.cutout = k < cut.size() && cut[k] && part.texture != gm::kNoTexture;
            if (part.cutout != (pass == 1)) continue;
            part.first = static_cast<uint32_t>(model.vertices.size());
            part.count = static_cast<uint32_t>(parts[k].vertices.size());
            model.vertices.insert(model.vertices.end(), parts[k].vertices.begin(), parts[k].vertices.end());
            model.parts.push_back(part);
            triangles += static_cast<int>(part.count / 3);
        }
    }
    const size_t vertexBytes = model.vertices.size() * sizeof(gm::Vertex);
    const int textures = static_cast<int>(model.textures.size());
    ok = !model.vertices.empty() && gadgetmesh::SetRuntimeModel(gm::kDeadBody, std::move(model));
    const uint64_t ms = GetTickCount64() - start;
    if (ok) {
        Log("%s: Jin's own model read from the install in %llu ms (%s look): %d of %zu mesh(es), %zu part(s), %d "
            "triangles (%.1f MB), %d of %d colour texture(s) (%.1f MB, block-compressed as stored), %d joints (%d of the "
            "cloth's own on the nearest), %s, box %.0f x %.0f x %.0f cm%s",
            kName, static_cast<unsigned long long>(ms), source.c_str(), meshesRead, names.size(), parts.size(),
            triangles, vertexBytes / 1048576.0, textures, texturesWanted, textureBytes / 1048576.0,
            static_cast<int>(pkg.joints.size()), cloth,
            settled.ok ? "fallen by the ragdoll" : "posed dead (arms down, head fallen) and laid on his back", extent[0],
            extent[1], extent[2], unskinned ? " (some vertices had no joints: left at rest)" : "");
        if (!missing.empty()) Log("%s: meshes NOT drawn: %s", kName, missing.c_str());
        if (!badTextures.empty()) Log("%s: textures NOT read (their parts in flat grey): %s", kName, badTextures.c_str());
    } else {
        Log("%s: FAILED: Jin's own model gave nothing to draw (%s%s)", kName, missing.empty() ? "no mesh" : "meshes: ",
            missing.c_str());
    }
    std::lock_guard lock(g_mu);
    g_meshBusy = false;
    if (ok && settled.ok && (g_placeGen != field.gen || !g_layout.known)) {
        // Fallen onto the ground of a place that is no longer the body's: read again at the next moment.
        Log("%s: the place changed while the body fell: it is read again at the next moment", kName);
        ok = false;
        gadgetmesh::SetRuntimeShape(gm::kDeadBody, {});
    }
    g_meshReady = ok;
    if (ok && extent[0] > 10.0f) g_half = 0.5f * extent[0];
    if (ok) g_radius = radius;
    if (ok && settled.ok && g_weapons && !g_bladesAsked) {
        // The blades clear of the fallen body, each over its own ground (the grid's, where it reaches).
        const float ky = std::min(-75.0f, settled.lo[1] - 25.0f), ty = std::min(-65.0f, settled.lo[1] - 20.0f);
        LayBlades(&g_layout, settled.lo[1], g_layout.origin[2] + field.field.At(25.0f, ky),
                      g_layout.origin[2] + field.field.At(-45.0f, ty));
        Log("%s: the blades will lie clear of the fallen body (its edge %.0f cm toward the samurai)", kName,
            -settled.lo[1]);
    }
}

void StartJin(const std::wstring& dir, std::vector<std::string> names, const char* source) {
    // g_mu held by the caller.
    g_meshBusy = true;
    g_meshReady = false;
    g_lookWanted.store(false, std::memory_order_relaxed);
    std::thread(LoadJin, dir, std::move(names), std::string(source)).detach();
}

}  // namespace

// --- The control thread -------------------------------------------------------------------------------

namespace {
// The game's thread: Jin alive again after a death (the respawn), handled at the next Tick.
void OnJinDeath(spirit::DeathEvent event, uintptr_t) {
    if (event == spirit::DeathEvent::Back) g_respawned.store(true, std::memory_order_relaxed);
}
}  // namespace

void Configure(const std::wstring& dir, bool body, int pose, bool weapons, int distanceCm, bool ragdoll, bool test) {
    static bool listening = false;  // the control thread only
    if (!listening) {
        listening = true;
        spirit::OnDeath(&OnJinDeath);
    }
    std::lock_guard lock(g_mu);
    g_test = test;
    g_dir = dir;
    g_ragdoll = ragdoll;
    g_body = body;
    g_pose = pose >= 0 && pose < spiritcreator::kPoseCount ? pose : 0;
    g_weapons = weapons;
    g_distance = distanceCm;
    if (body && !g_meshBusy && g_meshPose != g_pose && spiritcreator::kPoses[g_pose].mesh == nullptr) {
        // Jin's own model: read once the moment asks (his look then), MomentAsked.
        g_meshPose = g_pose;
        g_meshReady = false;
        gadgetmesh::SetRuntimeShape(gadgetmesh::kDeadBody, {});
    } else if (body && !g_meshBusy && g_meshPose != g_pose) {
        g_meshPose = g_pose;
        g_meshBusy = true;
        g_meshReady = false;
        Log("%s: reading %s from the install (a worker at the lowest priority)", kName,
            spiritcreator::kPoses[g_pose].mesh);
        std::thread(LoadMesh, dir, g_pose).detach();
    }
}

void MomentAsked(bool test) {
    std::lock_guard lock(g_mu);
    g_path = test ? "TEST (spirit_creator.txt test: once per mod start on any save, and again at each respawn)"
                  : "the spirit start of a new game";
    if (g_body || g_weapons) Log("%s: laid by %s", kName, g_path);
    if (g_body && spiritcreator::kPoses[g_pose].mesh == nullptr && !g_meshBusy && !g_meshReady &&
        !OwnLook(g_pose)) {
        Log("%s: the fallen samurai: Jin's default body in the broken samurai armour (`body own` wears the "
            "samurai's own look)",
            kName);
        StartJin(g_dir, std::vector<std::string>(std::begin(kDefaultLook), std::end(kDefaultLook)), "the fallen");
    } else if (g_body && spiritcreator::kPoses[g_pose].mesh == nullptr && !g_meshBusy && !g_meshReady) {
        g_lookWanted.store(true, std::memory_order_relaxed);
        g_lookAskedAt = GetTickCount64();
        Log("%s: Jin's look is wanted (the moment asks): his shown groups read at the next image", kName);
    }
    if (!(g_body || g_weapons) || g_layout.known || g_wantPlace) return;
    g_wantPlace = true;
    g_wantedAt = GetTickCount64();
    g_wantGround.store(true, std::memory_order_relaxed);
    Log("%s: the place is wanted (the moment asks for the Samurai page): %.1f m from the samurai, the way the "
        "samurai looks first, found by the game's rays",
        kName, g_distance / 100.0);
}

void MomentEnded(const char* how) {
    std::lock_guard lock(g_mu);
    if (g_body && !g_beatAt) {
        g_beatAt = GetTickCount64() + 500;  // a moment after the menu closes
        g_beatSound.store(true, std::memory_order_relaxed);
        Log("%s: the beat after %s: the samurai's spirit rises from the body for %.0f s, the spawn-in sound at it",
            kName, how ? how : "the moment", kWakeSeconds);
    }
    if (!g_weapons) return;
    const uint64_t now = GetTickCount64();
    if (g_layout.known) {
        AskBladesLocked(now);
        return;
    }
    g_bladesWanted = true;
    if (!g_wantPlace) {
        g_wantPlace = true;
        g_wantedAt = now;
        g_wantGround.store(true, std::memory_order_relaxed);
    }
    Log("%s: the moment ended (%s): the blades wait for the place", kName, how ? how : "?");
}

namespace {
// Everything cleared (g_mu held). True when there was something to clear.
bool ResetLocked() {
    const bool had = g_layout.known || g_wantPlace || g_lay[0].has || g_lay[1].has;
    g_layout = Layout{};
    ++g_placeGen;
    g_field = FieldState{};
    g_wantField.store(false, std::memory_order_relaxed);
    g_bladesAsked = false;
    g_beatAt = 0;
    g_beatSound.store(false, std::memory_order_relaxed);
    // Jin's own model: his look read again at the next moment (a new game's samurai).
    if (spiritcreator::kPoses[g_pose].mesh == nullptr && !g_meshBusy) {
        g_meshReady = false;
        g_meshPose = -1;
        g_lookWanted.store(false, std::memory_order_relaxed);
    }
    g_wantPlace = false;
    g_bladesWanted = false;
    g_lay[0] = Ask{};
    g_lay[1] = Ask{};
    g_wantGround.store(false, std::memory_order_relaxed);
    return had;
}

// A respawn (g_mu held): the body cleared, or, with `test`, laid again beside the samurai (a new place, a new
// fall, Jin's look read again; the blades stay with him: they are laid only at the moment's end).
void RespawnLocked() {
    const bool laid = g_layout.known || g_wantPlace || g_meshBusy || g_meshReady;
    const AtRespawn what = OnRespawn(g_test, g_body, laid);
    if (what == AtRespawn::kNothing) return;
    if (g_meshBusy) {
        Log("%s: the respawn: Jin's model is still being read: %s at the next respawn", kName, AtRespawnName(what));
        return;
    }
    ResetLocked();
    if (what == AtRespawn::kClear) {
        Log("%s: the respawn: %s: not drawn again in this world", kName, AtRespawnName(what));
        return;
    }
    g_path = "TEST (spirit_creator.txt test: laid again at a respawn)";
    Log("%s: the respawn: %s; the blades stay with the samurai", kName, AtRespawnName(what));
    if (spiritcreator::kPoses[g_pose].mesh == nullptr) {
        g_meshPose = g_pose;  // else Configure's next pass takes the model read now for a new pose's and drops it
        if (OwnLook(g_pose)) {
            g_lookWanted.store(true, std::memory_order_relaxed);
            g_lookAskedAt = GetTickCount64();
        } else {
            StartJin(g_dir, std::vector<std::string>(std::begin(kDefaultLook), std::end(kDefaultLook)), "the fallen");
        }
    }
    g_wantPlace = true;
    g_wantedAt = GetTickCount64();
    g_wantGround.store(true, std::memory_order_relaxed);
}
}  // namespace

void Reset(const char* why) {
    std::lock_guard lock(g_mu);
    if (ResetLocked()) {
        Log("%s: cleared (%s): the body is no longer drawn; blades already lying stay where they are", kName, why);
    }
}

void Tick() {
    const uint64_t now = GetTickCount64();
    float feet[3];
    float gaze = 0.0f;
    const bool seen = Seen(feet, &gaze, now);
    std::lock_guard lock(g_mu);
    if (g_respawned.exchange(false, std::memory_order_relaxed)) RespawnLocked();
    if (g_lookWanted.load(std::memory_order_relaxed) && !g_meshBusy && now - g_lookAskedAt >= kLookWaitMs) {
        Log("%s: Jin's look was not read in %.0f s: the fallen look (the broken samurai armour, his hair and beard)",
            kName, kLookWaitMs / 1000.0);
        StartJin(g_dir, std::vector<std::string>(std::begin(kDefaultLook), std::end(kDefaultLook)), "the default");
    }
    if (g_wantPlace && now - g_wantedAt >= kGroundWaitMs && seen) {
        // No ray answered on the camera's thread: the gaze's way, at his feet's height.
        CommitLocked(Lay(feet, gaze, static_cast<float>(g_distance), feet[2]), now, false);
        Log("%s: NO ray on the camera's thread in %.0f s: the body lies %.1f m the way the samurai looks, at the "
            "feet's height (%.0f, %.0f, %.0f) (a guess: it may float or sink on a slope)",
            kName, kGroundWaitMs / 1000.0, g_distance / 100.0, g_layout.origin[0], g_layout.origin[1],
            g_layout.origin[2]);
    } else if (g_wantPlace && now - g_wantedAt >= kPlaceGiveUpMs) {
        g_wantPlace = false;
        g_bladesWanted = false;
        g_wantGround.store(false, std::memory_order_relaxed);
        Log("%s: FAILED: the samurai's feet were not read for %.0f s: no place, no body, no blades laid", kName,
            kPlaceGiveUpMs / 1000.0);
    }
    for (int w = 0; w < 2; ++w) {
        if (g_lay[w].has && now - g_lay[w].at >= kLayWaitMs) {
            g_lay[w].has = false;
            Log("%s: FAILED: %s was NOT laid in %.0f s (not on the belt: in a hand, on the ground, or no_katana.txt): "
                "it stays with the samurai",
                kName, BladeName(w), kLayWaitMs / 1000.0);
        }
    }
    if (g_censusAt == 0) g_censusAt = now;
    if (now - g_censusAt >= kCensusMs) {
        if (g_shown > 0 || g_far > 0 || g_outOfView > 0) {
            Log("%s: drawn in %d image(s) in the last 10 s (on the GPU: %u vertices), left out of %d out of view and %d "
                "beyond %.0f m; the nearest eye %.1f m away (laid by %s)",
                kName, g_shown, gadgetmesh::RuntimeShapeOnGpu(gadgetmesh::kDeadBody), g_outOfView, g_far,
                kMostShownCm / 100.0, g_nearest / 100.0, g_path);
        }
        g_censusAt = now;
        g_shown = 0;
        g_far = 0;
        g_outOfView = 0;
        g_nearest = 1.0e30f;
    }
}

// --- The game's thread ----------------------------------------------------------------------------------

void OnBody(const feature::BodyCtx& c) {
    if (g_lookWanted.load(std::memory_order_relaxed) && c.jin && c.bodyHero) {
        // His look now (before the creator changes it): his shown groups, read fresh here (reads only).
        std::vector<std::string> names;
        const char* why = "";
        const bool own = ReadLook(c.jin, &names, &why);
        std::lock_guard lock(g_mu);
        if (g_lookWanted.load(std::memory_order_relaxed) && !g_meshBusy) {
            if (own) {
                std::string list;
                for (const std::string& n : names) list += (list.empty() ? "" : " ") + n;
                Log("%s: Jin's look read from his model: %zu shown mesh group(s): %s", kName, names.size(), list.c_str());
                StartJin(g_dir, std::move(names), "his own");
            } else {
                Log("%s: Jin's look NOT read (%s): the default look", kName, why);
                StartJin(g_dir, std::vector<std::string>(std::begin(kDefaultLook), std::end(kDefaultLook)), "the default");
            }
        }
    }
    if (g_beatSound.load(std::memory_order_relaxed) && c.jin) {
        // The cue to look toward the body: the game's spawn-in sound played there (chihomura's audio
        // spawn, the spirit's wake's own call), once its place is known and the beat has begun.
        float at[3] = {};
        bool due = false;
        {
            std::lock_guard lock(g_mu);
            due = g_layout.known && g_beatAt && GetTickCount64() >= g_beatAt;
            if (due) {
                std::memcpy(at, g_layout.origin, sizeof(at));
                at[2] += 30.0f;
            }
        }
        if (due && g_beatSound.exchange(false)) {
            const int played = chihomura::SoundPlayOnce(c.jin, fxcat::NameHash(kBeatSound), at);
            Log("%s: the beat's sound (%s) %s at the body (%.0f, %.0f, %.0f)", kName, kBeatSound,
                played == 1 ? "played" : played == -1 ? "NOT played (the audio code not found)" : "NOT played", at[0],
                at[1], at[2]);
        }
    }
    if (!g_wantGround.load(std::memory_order_relaxed) || !c.jin || !c.bodyHero || !std::isfinite(c.gaze)) return;
    float feet[3];
    if (!ReadFeet(c.jin, feet)) return;
    std::lock_guard lock(g_seenMu);
    std::memcpy(g_feetSeen, feet, sizeof(feet));
    g_gazeSeen = c.gaze;
    g_seenAt = GetTickCount64();
}

// --- The camera update ----------------------------------------------------------------------------------

bool WantsGround() {
    return g_wantGround.load(std::memory_order_relaxed) || g_wantField.load(std::memory_order_relaxed);
}

namespace {
// The ragdoll's ground (the camera's thread): a few of the grid's rays each update, straight down at each
// grid point of the place's frame; the grid made whole once all are cast (FallenRagdoll.h Complete).
void FieldRays(uintptr_t ignore) {
    Layout l;
    int from = 0;
    {
        std::lock_guard lock(g_mu);
        if (!g_field.asked || g_field.done || !g_layout.known) return;
        l = g_layout;
        from = g_field.next;
    }
    const int total = fallen::kFieldNx * fallen::kFieldNy;
    const fallen::Field grid = fallen::GameGrid();
    float h[kFieldRaysAnUpdate] = {};
    bool has[kFieldRaysAnUpdate] = {};
    const int to = std::min(total, from + kFieldRaysAnUpdate);
    for (int k = from; k < to; ++k) {
        float x = 0.0f, y = 0.0f;
        fallen::Spot(grid, k, &x, &y);
        const float at[2] = {l.origin[0] + l.x[0] * x + l.y[0] * y, l.origin[1] + l.x[1] * x + l.y[1] * y};
        const float a[3] = {at[0], at[1], l.groundZ + kFieldAboveCm};
        const float b[3] = {at[0], at[1], l.groundZ - kFieldBelowCm};
        float hit[3], normal[3];
        int surface = -1;
        const bool met = groundray::CastSolid(a, b, ignore, groundray::kGroundFlags, hit, normal, &surface);
        has[k - from] = met && std::isfinite(hit[2]) && surface != kWater && surface != kPuddle;
        h[k - from] = hit[2] - l.origin[2];
    }
    std::lock_guard lock(g_mu);
    if (!g_field.asked || g_field.done || g_field.next != from) return;
    for (int k = from; k < to; ++k) {
        g_field.field.h[k] = h[k - from];
        g_field.field.has[k] = has[k - from];
    }
    g_field.next = to;
    if (to < total) return;
    g_field.done = true;
    g_wantField.store(false, std::memory_order_relaxed);
    g_field.ok = fallen::Complete(&g_field.field, l.groundZ - l.origin[2], &g_field.answered, &g_field.why);
    g_field.slope = g_field.ok ? fallen::SlopeDegrees(g_field.field) : 0.0f;
    if (g_field.ok) {
        Log("%s: the ground under the body: %d of %d rays met it (%.1f x %.1f m), slope %.0f deg", kName, g_field.answered,
            total, (fallen::kFieldNx - 1) * fallen::kFieldDx / 100.0, (fallen::kFieldNy - 1) * fallen::kFieldDy / 100.0,
            g_field.slope);
    } else {
        Log("%s: the ground under the body NOT known (%s: %d of %d rays): it will be laid out", kName, g_field.why,
            g_field.answered, total);
    }
}
}  // namespace

void FindGround(uintptr_t ignore) {
    if (!ignore || !groundray::CanCast()) return;
    FieldRays(ignore);
    if (!g_wantGround.load(std::memory_order_relaxed)) return;
    const uint64_t now = GetTickCount64();
    float feet[3];
    float gaze = 0.0f;
    if (!Seen(feet, &gaze, now)) return;
    float distance, half;
    {
        std::lock_guard lock(g_mu);
        if (!g_wantPlace) return;
        distance = static_cast<float>(g_distance);
        half = g_half;
    }
    float headings[kCandidates];
    Headings(gaze, headings);
    const char* whys[kCandidates] = {};
    int chosen = -1;
    float groundZ = feet[2];
    int surface = -1;
    for (int i = 0; i < kCandidates && chosen < 0; ++i) {
        float spots[3][2];
        RaySpots(feet, headings[i], distance, half, spots);
        Ground g[3];
        for (int r = 0; r < 3; ++r) {
            const float from[3] = {spots[r][0], spots[r][1], feet[2] + kRayAboveCm};
            const float to[3] = {spots[r][0], spots[r][1], feet[2] - kRayBelowCm};
            float at[3], normal[3];
            int s = -1;
            g[r].hit = groundray::CastSolid(from, to, ignore, groundray::kGroundFlags, at, normal, &s);
            g[r].z = at[2];
            g[r].surface = s;
        }
        float z = 0.0f;
        if (Usable(g, feet[2], &z, &whys[i])) {
            chosen = i;
            groundZ = z;
            surface = g[0].surface;
        }
    }
    std::lock_guard lock(g_mu);
    if (!g_wantPlace) return;
    if (chosen >= 0) {
        CommitLocked(Lay(feet, headings[chosen], distance, groundZ), now, true);
        Log("%s: lies %.1f m from the samurai, %+.0f deg from the gaze (try %d of %d), on %s %+.0f cm from the "
            "feet, at (%.0f, %.0f, %.0f)",
            kName, distance / 100.0, (headings[chosen] - gaze) * 57.29578f, chosen + 1, kCandidates,
            nativedrop::SurfaceName(surface), groundZ - feet[2],
            g_layout.origin[0], g_layout.origin[1], g_layout.origin[2]);
    } else {
        CommitLocked(Lay(feet, gaze, distance, feet[2]), now, true);
        Log("%s: NO usable ground in %d tries (the gaze's way: %s): it lies the way the samurai looks at the feet's "
            "height (a guess)",
            kName, kCandidates, whys[0] ? whys[0] : "?");
    }
}

// --- The overlays and the draw machines -------------------------------------------------------------------

bool Placed(const float camera[16], float tanH, float tanV, gadgetmesh::Placed* out) {
    std::lock_guard lock(g_mu);
    if (!g_body || !g_meshReady || !g_layout.known) return false;
    const float* eye = camera + 12;
    const Sight sight = BodySight(g_layout, g_radius, camera, tanH, tanV);
    if (sight != Sight::kDrawn) {
        ++(sight == Sight::kFar ? g_far : g_outOfView);
        return false;
    }
    *out = BodyPlaced(g_layout);
    ++g_shown;
    const float d = std::sqrt((eye[0] - g_layout.origin[0]) * (eye[0] - g_layout.origin[0]) +
                              (eye[1] - g_layout.origin[1]) * (eye[1] - g_layout.origin[1]) +
                              (eye[2] - g_layout.origin[2]) * (eye[2] - g_layout.origin[2]));
    if (d < g_nearest) g_nearest = d;
    return true;
}

bool AddToScene(uint64_t now, flame::Scene* scene) {
    if (!scene) return false;
    Layout l;
    float half = 0.0f, seconds = -1.0f;
    {
        std::lock_guard lock(g_mu);
        if (!g_body || !g_meshReady || !g_beatAt || now < g_beatAt) return false;
        l = g_layout;
        half = g_half;
        seconds = static_cast<float>(now - g_beatAt) / 1000.0f;
    }
    flame::Tongue tongues[kWakeTongues];
    const int n = WakeTongues(l, half, seconds, tongues);
    if (n == 0) return false;
    if (scene->count <= 0) {
        *scene = flame::Scene();
        scene->strength = 1.0f;
        scene->intensity = 1.0f;
        const int ramp = flame::RampIndex("spirit");
        const flame::Ramp& r = flame::kRamps[ramp >= 0 ? ramp : 0];
        std::memcpy(scene->color, r.color, sizeof(scene->color));
        scene->dark = r.dark;
        scene->rim = r.rim;
        scene->count = 0;
    }
    int added = 0;
    for (int i = 0; i < n && scene->count < flame::kTongues; ++i) {
        scene->tongue[scene->count++] = tongues[i];
        ++added;
    }
    return added > 0;
}

bool TakeLay(int which, float place[16]) {
    if (which != kKatana && which != kTanto) return false;
    std::lock_guard lock(g_mu);
    if (!g_lay[which].has) return false;
    std::memcpy(place, g_lay[which].m, sizeof(g_lay[which].m));
    g_lay[which].has = false;
    return true;
}

void NoteLaid(int which, bool ok, const char* why) {
    if (ok) {
        Log("%s: %s laid beside the body: Dropped, falling from %.0f cm (pick it up or pull it; until then the "
            "samurai has none to draw)",
            kName, BladeName(which), kWeaponDropCm);
    } else {
        Log("%s: FAILED: %s NOT laid beside the body (%s): it stays with the samurai", kName, BladeName(which),
            why ? why : "?");
    }
}

}  // namespace tsv::deadsamurai
