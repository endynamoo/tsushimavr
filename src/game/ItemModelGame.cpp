#include "game/ItemModelGame.h"

#include <windows.h>

#include <atomic>
#include <condition_variable>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "game/ClassBank.h"
#include "game/ItemInk.h"
#include "game/ItemModel.h"
#include "game/ItemModelIndex.h"
#include "game/ItemModelLoad.h"
#include "game/ItemModelTable.h"
#include "game/ItemShelf.h"

namespace tsv::itemmodels {
namespace {

namespace im = tsv::itemmodel;
namespace ink = tsv::iteminkdraw;
namespace shelf = tsv::itemshelf;
namespace dp = tsv::debugpanel;

constexpr const char* kName = "item models";
constexpr size_t kMostPictures = 32;      // kept (the least lately used go first)
constexpr uint64_t kShownMs = 1500;       // a picture not asked for this long is not drawn on
constexpr uint64_t kCensusMs = 10000;

std::mutex g_switchMu;
bool g_read = false;
std::atomic<bool> g_enabled{false};
std::wstring g_dir;

enum class State : uint8_t { Wanted, Loading, Ready, Failed };

struct Model {
    State state = State::Wanted;
    std::shared_ptr<const im::Model> model;
    im::Pose pose;
};

struct Picture {
    std::string key;  // Key() of the rest
    std::string mesh;
    int w = 0, h = 0, rarity = -1;
    bool dim = false, bgra = false, turning = false;
    int want = 0;        // the step asked
    int drawn = -1;      // the step in `art` (-1: none yet)
    bool failed = false;
    bool busy = false;
    uint64_t asked = 0;  // the last ask's tick
    dp::Canvas art;
};

std::mutex g_mu;
std::condition_variable g_cv;
std::map<std::string, Model> g_models;   // by mesh name
std::vector<std::unique_ptr<Picture>> g_pictures;
std::atomic<uint64_t> g_version{0};
std::atomic<bool> g_started{false};

std::string Key(const std::string& mesh, int w, int h, int rarity, bool dim, bool bgra, bool turning) {
    return mesh + "|" + std::to_string(w) + "x" + std::to_string(h) + "|" + std::to_string(rarity) + (dim ? "d" : "") +
           (bgra ? "b" : "") + (turning ? "t" : "");
}

// --- The install's archives (the worker's) -----------------------------------------------------------

// A file of cache_pc\psarc, its raw reader (the handle kept for the process: the worker's only).
classbank::FileRead OpenFile(const std::string& name) {
    std::wstring path = g_dir + L"cache_pc\\psarc\\";
    for (const char c : name) path += static_cast<wchar_t>(c);
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        Log("%s: %s could not be opened (error %lu)", kName, name.c_str(), GetLastError());
        return classbank::FileRead();
    }
    return [h](uint64_t offset, void* dst, size_t n) {
        uint8_t* p = static_cast<uint8_t*>(dst);
        while (n) {
            OVERLAPPED o{};
            o.Offset = static_cast<DWORD>(offset & 0xFFFFFFFFu);
            o.OffsetHigh = static_cast<DWORD>(offset >> 32);
            const DWORD want = n > (1u << 30) ? (1u << 30) : static_cast<DWORD>(n);
            DWORD got = 0;
            if (!ReadFile(h, p, want, &got, &o) || got == 0) return false;
            p += got;
            n -= got;
            offset += got;
        }
        return true;
    };
}

im::Archives& TheArchives() {
    static im::Archives archives(OpenFile);
    return archives;
}

// --- The worker -------------------------------------------------------------------------------------

struct Census {
    uint64_t since = 0;
    int pictures = 0;
    double ms = 0.0, most = 0.0;
};

void Work() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
    Census census;
    for (;;) {
        std::string loadMesh;
        Picture* job = nullptr;
        std::shared_ptr<const im::Model> model;
        im::Pose pose;
        Picture copy;
        {
            std::unique_lock lock(g_mu);
            g_cv.wait_for(lock, std::chrono::milliseconds(100));
            const uint64_t now = GetTickCount64();
            for (auto& [name, m] : g_models) {
                if (m.state == State::Wanted) {
                    m.state = State::Loading;
                    loadMesh = name;
                    break;
                }
            }
            if (loadMesh.empty()) {
                for (auto& p : g_pictures) {
                    if (p->busy || p->failed || now - p->asked > kShownMs) continue;
                    if (p->drawn == p->want) continue;
                    auto it = g_models.find(p->mesh);
                    if (it == g_models.end()) continue;
                    if (it->second.state == State::Failed) {
                        p->failed = true;
                        continue;
                    }
                    if (it->second.state != State::Ready) continue;
                    p->busy = true;
                    job = p.get();
                    model = it->second.model;
                    pose = it->second.pose;
                    copy.w = p->w;
                    copy.h = p->h;
                    copy.rarity = p->rarity;
                    copy.dim = p->dim;
                    copy.bgra = p->bgra;
                    copy.turning = p->turning;
                    copy.want = p->want;
                    break;
                }
            }
        }
        if (!loadMesh.empty()) {
            const int at = im::IndexOf(loadMesh.c_str());
            const ULONGLONG t0 = GetTickCount64();
            auto made = std::make_shared<im::Model>();
            im::Loaded info;
            const char* why = "not in the index";
            const bool ok = at >= 0 && im::LoadIndexed(im::index::kMeshes[at], &TheArchives(), made.get(), &info, &why);
            const int cls = info.cls, parts = info.parts;
            if (info.refused) {
                Log("%s: %s: %d record(s) refused (%s)", kName, loadMesh.c_str(), info.refused, info.refusedWhy);
            }
            const im::Pose pz = ok ? im::PoseFor(loadMesh.c_str(), *made) : im::Pose{};
            {
                std::lock_guard lock(g_mu);
                Model& m = g_models[loadMesh];
                m.state = ok ? State::Ready : State::Failed;
                if (ok) {
                    m.model = made;
                    m.pose = pz;
                }
            }
            if (ok) {
                Log("%s: %s read from the install: %d part(s) of detail class %d, %d triangles, %d vertices, box %.0f x %.0f x "
                    "%.0f cm, %s, in %llu ms",
                    kName, loadMesh.c_str(), parts, cls, made->Triangles(), made->Vertices(), made->hi[0] - made->lo[0],
                    made->hi[1] - made->lo[1], made->hi[2] - made->lo[2], pz.lying ? "long (drawn along the diagonal, rocking)"
                                                                                   : "turning about its up",
                    static_cast<unsigned long long>(GetTickCount64() - t0));
            } else {
                Log("%s: %s NOT read from the install (%s): its icon is shown instead", kName, loadMesh.c_str(), why);
            }
            g_version.fetch_add(1);
            continue;
        }
        if (!job) continue;
        LARGE_INTEGER f, a, b;
        QueryPerformanceFrequency(&f);
        QueryPerformanceCounter(&a);
        ink::Look look;
        look.accent = copy.rarity >= 0 ? shelf::RarityColour(copy.rarity) : shelf::kPaper;
        look.rim = copy.rarity >= 0 ? 0.55f : 0.25f;
        look.alpha = copy.dim ? 0.55f : 1.0f;
        dp::Canvas art;
        const float turn = copy.turning ? ink::TurnAt(pose, shelf::PhaseOf(copy.want)) : (pose.lying ? 0.0f : 0.6f);
        ink::Draw(*model, pose, turn, copy.w, copy.h, copy.bgra, look, &art);
        QueryPerformanceCounter(&b);
        const double ms = 1000.0 * static_cast<double>(b.QuadPart - a.QuadPart) / static_cast<double>(f.QuadPart);
        {
            std::lock_guard lock(g_mu);
            job->art = std::move(art);
            job->drawn = copy.want;
            job->busy = false;
        }
        g_version.fetch_add(1);
        const uint64_t now = GetTickCount64();
        if (!census.since) census.since = now;
        ++census.pictures;
        census.ms += ms;
        if (ms > census.most) census.most = ms;
        if (now - census.since >= kCensusMs) {
            Log("%s: %d picture(s) drawn in the last %.0f s on the worker (lowest priority): %.1f ms each, the longest %.1f "
                "ms",
                kName, census.pictures, static_cast<double>(now - census.since) / 1000.0, census.ms / census.pictures,
                census.most);
            census = Census{};
            census.since = now;
        }
    }
}

}  // namespace

bool Enabled(const std::wstring& dir) {
    std::lock_guard lock(g_switchMu);
    if (!g_read) {
        g_read = true;
        g_dir = dir;
        // The launcher's run override first (SwitchFiles.h), then the file's words.
        bool there = false;
        const bool forced = switches::Override(dir, L"item_models.txt") == runoverride::Say::Off;
        const std::string text = forced ? std::string() : switches::SwitchText(dir, L"item_models.txt", &there);
        const bool on = !forced && there && text.find("off") == std::string::npos;
        g_enabled.store(on);
        Log("%s: item_models.txt %s: the Equipment page shows %s", kName,
            forced ? "turned away for this run (the launcher)" : !there ? "not there" : on ? "there" : "says off",
            on ? "each piece's own game model, read from this install (cache_pc/psarc) on a worker"
               : "words and icons only (as before)");
    }
    return g_enabled.load();
}

bool Enabled() { return g_enabled.load(); }

bool BlitModel(dp::Canvas* c, const itemshelf::Cell& cell, int x, int y, int w, int h) {
    if (!g_enabled.load() || cell.mesh.empty() || w <= 0 || h <= 0) return false;
    if (!g_started.exchange(true)) {
        std::thread(Work).detach();
        Log("%s: the worker started (it reads the meshes and draws their pictures; the menu only blits them)", kName);
    }
    const uint64_t now = GetTickCount64();
    const std::string key = Key(cell.mesh, w, h, cell.rarity, cell.dim, c->bgra, cell.turning);
    bool wake = false, drawn = false;
    {
        std::lock_guard lock(g_mu);
        auto mi = g_models.find(cell.mesh);
        if (mi == g_models.end()) {
            g_models[cell.mesh] = Model{};
            wake = true;
        } else if (mi->second.state == State::Failed) {
            return false;
        }
        Picture* pic = nullptr;
        for (auto& p : g_pictures) {
            if (p->key == key) pic = p.get();
        }
        if (!pic) {
            if (g_pictures.size() >= kMostPictures) {  // the least lately asked goes
                size_t oldest = g_pictures.size();
                for (size_t i = 0; i < g_pictures.size(); ++i) {
                    if (g_pictures[i]->busy) continue;
                    if (oldest == g_pictures.size() || g_pictures[i]->asked < g_pictures[oldest]->asked) oldest = i;
                }
                if (oldest < g_pictures.size()) g_pictures.erase(g_pictures.begin() + static_cast<long>(oldest));
            }
            auto p = std::make_unique<Picture>();
            p->key = key;
            p->mesh = cell.mesh;
            p->w = w;
            p->h = h;
            p->rarity = cell.rarity;
            p->dim = cell.dim;
            p->bgra = c->bgra;
            p->turning = cell.turning;
            pic = p.get();
            g_pictures.push_back(std::move(p));
        }
        pic->asked = now;
        const int want = cell.turning ? shelf::StepAt(now) : 0;
        if (want != pic->want || pic->drawn < 0) wake = true;
        pic->want = want;
        if (pic->drawn >= 0 && pic->art.width == w && pic->art.height == h) {
            shelf::Over(c, pic->art, x, y);
            drawn = true;
        }
    }
    if (wake) g_cv.notify_one();
    return drawn;
}

uint64_t Version() { return g_version.load(); }

}  // namespace tsv::itemmodels
