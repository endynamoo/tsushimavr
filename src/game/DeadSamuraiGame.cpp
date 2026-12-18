#include "game/DeadSamuraiGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "common/Log.h"
#include "feature/Feature.h"
#include "game/ClassBank.h"
#include "game/DeadSamurai.h"
#include "game/GroundRay.h"
#include "game/ItemModel.h"
#include "game/ItemModelIndex.h"
#include "game/ItemModelLoad.h"
#include "game/SpiritCreator.h"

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
std::wstring g_dir;
// The mesh: the pose loaded or loading (-1: none), whether the painter has its vertices.
int g_meshPose = -1;
bool g_meshBusy = false;
bool g_meshReady = false;
float g_half = kDefaultHalfCm;
// The place.
bool g_wantPlace = false;
uint64_t g_wantedAt = 0;
bool g_bladesWanted = false;  // asked once the place is known
Layout g_layout;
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
float g_nearest = 1.0e30f;

// Jin's feet and the gaze, from the game's thread while a place is wanted.
std::atomic<bool> g_wantGround{false};
std::mutex g_seenMu;
float g_feetSeen[3] = {};
float g_gazeSeen = 0.0f;
uint64_t g_seenAt = 0;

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
    for (int w = 0; w < 2; ++w) {
        g_lay[w].has = true;
        std::memcpy(g_lay[w].m, w == kKatana ? g_layout.katana : g_layout.tanto, sizeof(g_lay[w].m));
        g_lay[w].at = now ? now : 1;
    }
    Log("%s: the katana and the tanto are asked to lie beside the body (dropped from %.0f cm above the ground "
        "there; each waits for its blade on the belt, up to %.0f s)",
        kName, kWeaponDropCm, kLayWaitMs / 1000.0);
}

// The place chosen (g_mu held).
void CommitLocked(const Layout& l, uint64_t now) {
    g_layout = l;
    g_wantPlace = false;
    g_wantGround.store(false, std::memory_order_relaxed);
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

}  // namespace

// --- The control thread -------------------------------------------------------------------------------

void Configure(const std::wstring& dir, bool body, int pose, bool weapons, int distanceCm) {
    std::lock_guard lock(g_mu);
    g_dir = dir;
    g_body = body;
    g_pose = pose >= 0 && pose < spiritcreator::kPoseCount ? pose : 0;
    g_weapons = weapons;
    g_distance = distanceCm;
    if (body && !g_meshBusy && g_meshPose != g_pose) {
        g_meshPose = g_pose;
        g_meshBusy = true;
        g_meshReady = false;
        Log("%s: reading %s from the install (a worker at the lowest priority)", kName,
            spiritcreator::kPoses[g_pose].mesh);
        std::thread(LoadMesh, dir, g_pose).detach();
    }
}

void MomentAsked() {
    std::lock_guard lock(g_mu);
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

void Reset(const char* why) {
    std::lock_guard lock(g_mu);
    const bool had = g_layout.known || g_wantPlace || g_lay[0].has || g_lay[1].has;
    g_layout = Layout{};
    g_wantPlace = false;
    g_bladesWanted = false;
    g_lay[0] = Ask{};
    g_lay[1] = Ask{};
    g_wantGround.store(false, std::memory_order_relaxed);
    if (had) Log("%s: cleared (%s): the body is no longer drawn; blades already lying stay where they are", kName, why);
}

void Tick() {
    const uint64_t now = GetTickCount64();
    float feet[3];
    float gaze = 0.0f;
    const bool seen = Seen(feet, &gaze, now);
    std::lock_guard lock(g_mu);
    if (g_wantPlace && now - g_wantedAt >= kGroundWaitMs && seen) {
        // No ray answered on the camera's thread: the gaze's way, at his feet's height.
        CommitLocked(Lay(feet, gaze, static_cast<float>(g_distance), feet[2]), now);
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
        if (g_shown > 0) {
            Log("%s: drawn in %d image(s) in the last 10 s (on the GPU: %u vertices), the nearest eye %.1f m away",
                kName, g_shown, gadgetmesh::RuntimeShapeOnGpu(gadgetmesh::kDeadBody), g_nearest / 100.0);
        }
        g_censusAt = now;
        g_shown = 0;
        g_nearest = 1.0e30f;
    }
}

// --- The game's thread ----------------------------------------------------------------------------------

void OnBody(const feature::BodyCtx& c) {
    if (!g_wantGround.load(std::memory_order_relaxed) || !c.jin || !c.bodyHero || !std::isfinite(c.gaze)) return;
    float feet[3];
    if (!ReadFeet(c.jin, feet)) return;
    std::lock_guard lock(g_seenMu);
    std::memcpy(g_feetSeen, feet, sizeof(feet));
    g_gazeSeen = c.gaze;
    g_seenAt = GetTickCount64();
}

// --- The camera update ----------------------------------------------------------------------------------

bool WantsGround() { return g_wantGround.load(std::memory_order_relaxed); }

void FindGround(uintptr_t ignore) {
    if (!WantsGround() || !ignore || !groundray::CanCast()) return;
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
        CommitLocked(Lay(feet, headings[chosen], distance, groundZ), now);
        Log("%s: lies %.1f m from the samurai, %+.0f deg from the gaze (try %d of %d), on %s %+.0f cm from the "
            "feet, at (%.0f, %.0f, %.0f)",
            kName, distance / 100.0, (headings[chosen] - gaze) * 57.29578f, chosen + 1, kCandidates,
            nativedrop::SurfaceName(surface), groundZ - feet[2],
            g_layout.origin[0], g_layout.origin[1], g_layout.origin[2]);
    } else {
        CommitLocked(Lay(feet, gaze, distance, feet[2]), now);
        Log("%s: NO usable ground in %d tries (the gaze's way: %s): it lies the way the samurai looks at the feet's "
            "height (a guess)",
            kName, kCandidates, whys[0] ? whys[0] : "?");
    }
}

// --- The overlays and the draw machines -------------------------------------------------------------------

bool Placed(const float eye[3], gadgetmesh::Placed* out) {
    std::lock_guard lock(g_mu);
    if (!g_body || !g_meshReady || !InSight(g_layout, eye)) return false;
    *out = BodyPlaced(g_layout);
    ++g_shown;
    const float d = std::sqrt((eye[0] - g_layout.origin[0]) * (eye[0] - g_layout.origin[0]) +
                              (eye[1] - g_layout.origin[1]) * (eye[1] - g_layout.origin[1]) +
                              (eye[2] - g_layout.origin[2]) * (eye[2] - g_layout.origin[2]));
    if (d < g_nearest) g_nearest = d;
    return true;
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
