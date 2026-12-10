#include "game/CombatFxProbeGame.h"
#include "core/SwitchFiles.h"
#include "feature/Feature.h"

#include <windows.h>
#include <psapi.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "common/Log.h"
#include "debug/DebugTools.h"
#include "game/BlockHit.h"
#include "game/CombatFxProbe.h"
#include "game/GamePiecesGame.h"
#include "game/RoomMove.h"
#include "platform/CrashGuard.h"
#include "platform/Probe.h"

namespace tsv::combatfxprobe {
namespace {

// The full-screen fader (as TitleSceneGame.cpp's facts): the warp hands it to the fader at
// +0x91BC97; RGBA, its alpha at +0xC.
const pieces::Piece kFade = {"the full-screen fade", 0x91BC90,
                             "83 A3 28 02 00 00 BF 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8D 0D", 7,
                             3, 7, 0x14AFF80};
constexpr uintptr_t kFadeAlphaAt = 0xC;
// The visual settings' field names (CombatFxProbe.h), only checked for the log.
constexpr uintptr_t kNames = 0x181E2D0;

constexpr size_t kMaxRegion = 256ull << 20;              // bigger: pools of textures and such
constexpr size_t kMaxPages = (1536ull << 20) / kPage;    // 1.5 GB of pages looked at, at most
constexpr size_t kMaxCandidates = 500000;
constexpr size_t kMaxHits = 4000000;
constexpr int64_t kCalmMs = 5000;        // calm play before the rest is noted
constexpr int64_t kRestAgainMs = 180000; // and noted again after this
constexpr int64_t kFlagLookMs = 100;     // the look after a flag's rise (an L3 looks at once)
constexpr int kFoundLines = 24;
constexpr int64_t kLookMostMs = 8000;  // a look through memory stops after this

std::atomic<bool> g_on{false};
std::atomic<bool> g_started{false};
std::atomic<bool> g_stop{false};
std::wstring g_dir;  // set before the thread starts
HANDLE g_thread = nullptr;
std::atomic<uint32_t> g_fadeRva{0};

int64_t NowMs() {
    static const int64_t perMs = [] {
        LARGE_INTEGER f{};
        QueryPerformanceFrequency(&f);
        return f.QuadPart / 1000 > 0 ? f.QuadPart / 1000 : 1;
    }();
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    return now.QuadPart / perMs;
}

uintptr_t Base() { return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)); }

size_t ImageSize() {
    const uintptr_t base = Base();
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    return nt->OptionalHeader.SizeOfImage;
}

bool Copy(uintptr_t from, void* to, size_t bytes) {
    if (from < 0x10000) return false;
    __try {
        std::memcpy(to, reinterpret_cast<const void*>(from), bytes);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

float ReadFloat(uintptr_t at) {
    float v = NAN;
    return Copy(at, &v, sizeof(v)) ? v : NAN;
}

// --- The game's thread -------------------------------------------------------------------

Ring g_ring(4096);
Windows g_windows;
FlagEdge g_edge;
SYSTEMTIME g_windowLocal{};
float g_nearest = -1.0f;
int g_attacking = 0;
int64_t g_censusAt = 0;
int64_t g_calmFrom = 0;
std::atomic<int64_t> g_l3{0};
std::atomic<int64_t> g_calmSince{0};  // calm play since (0: not calm), for the thread
std::atomic<uintptr_t> g_tracked[kTracked];
std::atomic<uint32_t> g_trackedGen{0};

// --- Handed to the probe's thread ----------------------------------------------------------

struct Done {
    Windows::Window w;
    SYSTEMTIME local{};
    std::vector<Record> records;
    uintptr_t tracked[kTracked] = {};
};

std::mutex g_mutex;
std::deque<Done> g_done;
std::deque<std::pair<int64_t, Why>> g_triggers;

void Trigger(int64_t ms, Why why) {
    if (!g_windows.open()) GetLocalTime(&g_windowLocal);
    g_windows.Trigger(ms, why);
    std::lock_guard lock(g_mutex);
    if (g_triggers.size() < 16) g_triggers.emplace_back(ms, why);
}

// --- The probe's thread: the live finder -------------------------------------------------

struct PageMask {
    uintptr_t at;
    uint8_t mask[kMaskBytes];
};

PageMask* g_pages = nullptr;  // kMaxPages, VirtualAlloc'd: left out of the looks
size_t g_pageCount = 0;
Candidate* g_cands = nullptr;  // kMaxCandidates, VirtualAlloc'd: left out too
size_t g_candCount = 0;
std::unordered_map<uintptr_t, int> g_hits;
int64_t g_restAt = 0;
int g_looks = 0;
int g_windowFiles = 0;

struct Look {
    bool running = false;
    int64_t trigger = 0;
    Why why = Why::Flag;
    bool checked[kChecks] = {};
    int number = 0;
    size_t reused = 0;
} g_look;

bool Own(const MEMORY_BASIC_INFORMATION& m) {
    return m.AllocationBase == g_pages || m.AllocationBase == g_cands;
}

bool Scannable(const MEMORY_BASIC_INFORMATION& m, uintptr_t gameBase, uintptr_t gameEnd) {
    if (m.State != MEM_COMMIT) return false;
    if (m.Protect & (PAGE_GUARD | PAGE_NOCACHE | PAGE_WRITECOMBINE)) return false;
    const DWORD kind = m.Protect & 0xFF;
    const uintptr_t at = reinterpret_cast<uintptr_t>(m.BaseAddress);
    if (m.Type == MEM_PRIVATE) return kind == PAGE_READWRITE && m.RegionSize <= kMaxRegion && !Own(m);
    if (m.Type == MEM_IMAGE) {
        return (kind == PAGE_READWRITE || kind == PAGE_WRITECOPY) && at >= gameBase && at < gameEnd;
    }
    return false;
}

// The rest: every float that is exactly 0 in the pages that are in memory now (a page not in
// the working set is never read, so nothing is paged in or made).
void NoteRest() {
    const int64_t start = NowMs();
    const uintptr_t gameBase = Base();
    const uintptr_t gameEnd = gameBase + ImageSize();
    size_t n = 0, regions = 0, away = 0;
    bool full = false;
    static uint8_t page[kPage];
    PSAPI_WORKING_SET_EX_INFORMATION ws[512];
    MEMORY_BASIC_INFORMATION m{};
    for (uintptr_t a = 0x10000; !full && a < 0x7FFFFFFF0000ull &&
                                VirtualQuery(reinterpret_cast<void*>(a), &m, sizeof(m)) == sizeof(m);
         a = reinterpret_cast<uintptr_t>(m.BaseAddress) + m.RegionSize) {
        if (g_stop.load(std::memory_order_relaxed)) return;
        if (NowMs() - start > kLookMostMs) {
            full = true;  // slow memory (a mapped GPU heap?): what was noted is kept
            Log("combatfx probe: the rest took over %lld s: stopped there",
                static_cast<long long>(kLookMostMs / 1000));
            break;
        }
        if (!Scannable(m, gameBase, gameEnd)) continue;
        ++regions;
        const uintptr_t from = reinterpret_cast<uintptr_t>(m.BaseAddress);
        const size_t pages = m.RegionSize / kPage;
        for (size_t p = 0; p < pages && !full; p += 512) {
            const size_t count = std::min<size_t>(512, pages - p);
            for (size_t i = 0; i < count; ++i) {
                ws[i].VirtualAddress = reinterpret_cast<void*>(from + (p + i) * kPage);
            }
            if (!K32QueryWorkingSetEx(GetCurrentProcess(), ws,
                                      static_cast<DWORD>(count * sizeof(ws[0])))) {
                break;
            }
            for (size_t i = 0; i < count; ++i) {
                if (!ws[i].VirtualAttributes.Valid) {
                    ++away;
                    continue;
                }
                if (n >= kMaxPages) {
                    full = true;
                    break;
                }
                const uintptr_t at = from + (p + i) * kPage;
                if (!Copy(at, page, kPage)) continue;
                g_pages[n].at = at;
                ZeroMask(page, g_pages[n].mask);
                bool any = false;
                for (uint32_t b = 0; b < kMaskBytes && !any; ++b) any = g_pages[n].mask[b] != 0;
                if (any) ++n;  // a page with no 0 at all has nothing to rise
            }
        }
    }
    g_pageCount = n;
    g_restAt = NowMs();
    Log("combatfx probe: the rest noted: %llu pages (%llu MB) with zero floats, in %llu regions, "
        "in %lld ms (%llu pages not in memory left alone%s)",
        static_cast<unsigned long long>(n), static_cast<unsigned long long>(n * kPage >> 20),
        static_cast<unsigned long long>(regions), static_cast<long long>(g_restAt - start),
        static_cast<unsigned long long>(away), full ? "; the 1.5 GB cap was reached" : "");
}

// Just after a trigger: the floats that were 0 at rest and rose.
void LookForRisen(int64_t trigger, Why why) {
    const int64_t start = NowMs();
    g_candCount = 0;
    size_t reused = 0;
    static uint8_t page[kPage];
    uint16_t risen[kPageRiseMost];
    for (size_t i = 0; i < g_pageCount && g_candCount < kMaxCandidates; ++i) {
        if ((i & 1023) == 0 && NowMs() - start > kLookMostMs) break;  // slow memory: enough
        if (!Copy(g_pages[i].at, page, kPage)) continue;
        const int k = RisenInPage(page, g_pages[i].mask, risen);
        if (k < 0) {
            ++reused;
            continue;
        }
        for (int j = 0; j < k && g_candCount < kMaxCandidates; ++j) {
            Candidate& c = g_cands[g_candCount++];
            c = Candidate{};
            c.at = g_pages[i].at + static_cast<uintptr_t>(risen[j]) * 4;
            std::memcpy(&c.course[0], page + risen[j] * 4, 4);
        }
    }
    g_look = Look{};
    g_look.running = true;
    g_look.trigger = trigger;
    g_look.why = why;
    g_look.checked[0] = true;
    g_look.number = ++g_looks;
    g_look.reused = reused;
    Log("combatfx probe: look %d (%s), +%lld ms: %llu floats rose from 0 (%llu pages left out as "
        "reused), in %lld ms; followed to +3 s",
        g_look.number, WhyName(why), static_cast<long long>(start - trigger),
        static_cast<unsigned long long>(g_candCount), static_cast<unsigned long long>(reused),
        static_cast<long long>(NowMs() - start));
}

void CheckCandidates(int index) {
    for (size_t i = 0; i < g_candCount; ++i) {
        g_cands[i].course[index] = ReadFloat(g_cands[i].at);
    }
}

std::string Where(uintptr_t at) {
    char text[48];
    const uintptr_t base = Base();
    if (at >= base && at - base < ImageSize()) {
        std::snprintf(text, sizeof(text), "game+0x%llX", static_cast<unsigned long long>(at - base));
    } else {
        std::snprintf(text, sizeof(text), "0x%llX", static_cast<unsigned long long>(at));
    }
    return text;
}

std::wstring NextFile(const wchar_t* stem, int* counter) {
    for (int n = *counter + 1; n < 100000; ++n) {
        const std::wstring path = g_dir + stem + std::to_wstring(n) + L".log";
        if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
            *counter = n;
            return path;
        }
    }
    return L"";
}

int g_foundFiles = 0;

// +3 s: those back at exactly 0 rose and fell with the fight. The best are followed.
void FinishLook() {
    std::vector<Candidate> fell;
    size_t stayed = 0;
    for (size_t i = 0; i < g_candCount; ++i) {
        if (RoseAndFell(g_cands[i])) {
            fell.push_back(g_cands[i]);
        } else {
            ++stayed;
        }
    }
    std::sort(fell.begin(), fell.end(), [](const Candidate& a, const Candidate& b) { return a.at < b.at; });
    CountNeighbours(&fell);
    size_t again = 0;
    for (Candidate& c : fell) {
        auto it = g_hits.find(c.at);
        if (it == g_hits.end()) {
            if (g_hits.size() < kMaxHits) g_hits.emplace(c.at, 1);
            c.hits = 1;
        } else {
            c.hits = ++it->second;
            ++again;
        }
    }
    std::sort(fell.begin(), fell.end(), Better);
    const int follow = static_cast<int>(std::min<size_t>(kTracked, fell.size()));
    for (int i = 0; i < kTracked; ++i) {
        g_tracked[i].store(i < follow ? fell[i].at : 0, std::memory_order_relaxed);
    }
    g_trackedGen.fetch_add(1, std::memory_order_relaxed);
    if (fell.empty()) {
        Log("combatfx probe: look %d, +3 s: none rose and fell (%llu still up); nothing new to "
            "follow",
            g_look.number, static_cast<unsigned long long>(stayed));
    } else {
        const Candidate& best = fell[0];
        const Course course = CourseOf(best);
        Log("combatfx probe: look %d, +3 s: %llu rose and fell (%llu did in an earlier look too), "
            "%llu still up; following the best %d; best %s: 0 -> %.4g (peak at +%lld ms, back to 0 "
            "at +%lld ms), in %d looks, %d neighbours (combat_fx_probe_found_%d.log)",
            g_look.number, static_cast<unsigned long long>(fell.size()),
            static_cast<unsigned long long>(again), static_cast<unsigned long long>(stayed), follow,
            Where(best.at).c_str(), course.peak, static_cast<long long>(course.peakMs),
            static_cast<long long>(course.backMs), best.hits, best.neighbours, g_foundFiles + 1);
    }
    const std::wstring path = NextFile(L"combat_fx_probe_found_", &g_foundFiles);
    FILE* f = path.empty() ? nullptr : _wfopen(path.c_str(), L"w");
    if (f) {
        std::fprintf(f,
                     "# combat_fx_probe.txt: look %d (%s), the floats that were 0 at rest, rose, "
                     "and were 0 again by +3 s (docs/COMBAT-ENTRY-FX.md)\n"
                     "# %llu rose; %llu pages left out as reused; %llu rose and fell; %llu still up\n"
                     "# course: at the look, +0.5, +1, +1.5, +2, +3 s. hits: looks it rose and fell "
                     "in. neighbours: others within %d bytes this look.\n"
                     "# Around each: 32 floats from 64 bytes before it, now (at rest), [it] marked.\n",
                     g_look.number, WhyName(g_look.why), static_cast<unsigned long long>(g_candCount),
                     static_cast<unsigned long long>(g_look.reused),
                     static_cast<unsigned long long>(fell.size()), static_cast<unsigned long long>(stayed),
                     static_cast<int>(kNear));
        const int lines = static_cast<int>(std::min<size_t>(kFoundLines, fell.size()));
        for (int i = 0; i < lines; ++i) {
            const Candidate& c = fell[i];
            std::fprintf(f, "%2d %s hits %d neighbours %d course", i, Where(c.at).c_str(), c.hits,
                         c.neighbours);
            for (float v : c.course) std::fprintf(f, " %.4g", v);
            std::fprintf(f, "%s\n  around:", i < follow ? " (followed)" : "");
            const uintptr_t from = (c.at - 64) & ~static_cast<uintptr_t>(3);
            for (int k = 0; k < 32; ++k) {
                const uintptr_t at = from + static_cast<uintptr_t>(k) * 4;
                const float v = ReadFloat(at);
                std::fprintf(f, at == c.at ? " [%.4g]" : " %.4g", v);
            }
            std::fprintf(f, "\n");
        }
        std::fclose(f);
    }
    g_look.running = false;
}

std::string Clock(const SYSTEMTIME& t) {
    char text[16];
    std::snprintf(text, sizeof(text), "%02u:%02u:%02u.%03u", t.wHour, t.wMinute, t.wSecond,
                  t.wMilliseconds);
    return text;
}

// A window to combat_fx_probe_<n>.log, and its line in the log.
void WriteWindow(const Done& d) {
    const std::wstring path = NextFile(L"combat_fx_probe_", &g_windowFiles);
    FILE* f = path.empty() ? nullptr : _wfopen(path.c_str(), L"w");
    if (!f) {
        Log("combatfx probe: a window could not be written");
        return;
    }
    const int64_t t0 = d.w.first;
    std::fprintf(f,
                 "# combat_fx_probe.txt: the picture around a fight's start (docs/COMBAT-ENTRY-FX.md)\n"
                 "# window %d: %s at %s; from %+lld to %+lld ms; triggers:",
                 g_windowFiles, WhyName(d.w.why), Clock(d.local).c_str(),
                 static_cast<long long>(d.w.from - t0), static_cast<long long>(d.w.to - t0));
    for (int i = 0; i < d.w.triggers && i < 8; ++i) {
        std::fprintf(f, " %+lld %s", static_cast<long long>(d.w.at[i] - t0),
                     d.w.whys[i] == Why::Flag ? "flag" : "L3");
    }
    std::fprintf(f, "\n# the floats followed (the live finder's best, combat_fx_probe_found_*.log):");
    bool any = false;
    for (int i = 0; i < kTracked; ++i) {
        if (!d.tracked[i]) continue;
        any = true;
        std::fprintf(f, " v%d=%s", i, Where(d.tracked[i]).c_str());
    }
    std::fprintf(f, "%s\n", any ? "" : " none yet (they come +3 s after the first fight's start)");
    std::fprintf(f, "# ms frame scale flag play nearest attacking fade v0..v%d\n", kTracked - 1);
    float scaleMin = INFINITY, fadeMax = 0.0f;
    bool flagUp = false;
    std::vector<Point> series;
    uint32_t gen = d.records.empty() ? 0 : d.records[0].gen;
    const uint32_t lastGen = d.records.empty() ? 0 : d.records.back().gen;
    for (size_t i = 0; i < d.records.size(); ++i) {
        const Record& r = d.records[i];
        if (r.gen != gen) {
            gen = r.gen;
            std::fprintf(f, "# the floats followed changed here (a look finished)\n");
        }
        std::fprintf(f, "%+6lld %llu %.3f %d %d %.1f %d %.3f", static_cast<long long>(r.ms - t0),
                     static_cast<unsigned long long>(r.frame), r.timeScale, r.flag ? 1 : 0,
                     r.gameplay ? 1 : 0, r.nearest, r.attacking, r.fade);
        for (int k = 0; k < kTracked; ++k) {
            if (d.tracked[k]) std::fprintf(f, " %.4g", r.values[k]);
        }
        std::fprintf(f, "\n");
        if (std::isfinite(r.timeScale) && r.timeScale < scaleMin) scaleMin = r.timeScale;
        if (std::isfinite(r.fade) && r.fade > fadeMax) fadeMax = r.fade;
        if (r.ms >= t0 && r.flag) flagUp = true;
        if (d.tracked[0] && r.gen == lastGen) {
            series.push_back({r.ms - t0, r.values[0]});
        }
    }
    std::fclose(f);
    char best[160] = "no float followed yet";
    if (d.tracked[0] && !series.empty()) {
        const Summary s = Summarize(series, 1e-4f);
        if (s.moved) {
            std::snprintf(best, sizeof(best),
                          "best float v0 (%s): %.4g -> %.4g (peak at %+lld ms, back at %+lld ms)",
                          Where(d.tracked[0]).c_str(), s.rest, s.peak,
                          static_cast<long long>(s.peakMs), static_cast<long long>(s.backMs));
        } else {
            std::snprintf(best, sizeof(best), "best float v0 (%s): stayed at %.4g",
                          Where(d.tracked[0]).c_str(), s.rest);
        }
    }
    Log("combatfx probe: window %d: %s at %s (%d triggers); %s; time scale min %.2f; fader alpha "
        "max %.2f; flag %s after it; combat_fx_probe_%d.log",
        g_windowFiles, WhyName(d.w.why), Clock(d.local).c_str(), d.w.triggers, best,
        std::isfinite(scaleMin) ? scaleMin : -1.0f, fadeMax, flagUp ? "up" : "down", g_windowFiles);
}

DWORD WINAPI Worker(void*) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    while (!g_stop.load(std::memory_order_relaxed)) {
        Sleep(20);
        if (!g_on.load(std::memory_order_relaxed)) continue;
        std::deque<Done> done;
        std::deque<std::pair<int64_t, Why>> triggers;
        {
            std::lock_guard lock(g_mutex);
            done.swap(g_done);
            triggers.swap(g_triggers);
        }
        for (const Done& d : done) WriteWindow(d);
        const int64_t now = NowMs();
        if (g_pages && g_cands) {
            for (const auto& [ms, why] : triggers) {
                if (g_look.running) {
                    Log("combatfx probe: %s while look %d runs: no look of its own", WhyName(why),
                        g_look.number);
                    continue;
                }
                if (g_pageCount == 0) {
                    Log("combatfx probe: %s, but the rest is not noted yet (after %lld s of calm "
                        "play): no look",
                        WhyName(why), static_cast<long long>(kCalmMs / 1000));
                    continue;
                }
                const int64_t at = ms + (why == Why::Flag ? kFlagLookMs : 0);
                while (NowMs() < at && !g_stop.load(std::memory_order_relaxed)) Sleep(5);
                LookForRisen(ms, why);
            }
            if (g_look.running) {
                for (int k = 1; k < kChecks; ++k) {
                    if (!g_look.checked[k] && NowMs() >= g_look.trigger + kCheckMs[k]) {
                        CheckCandidates(k);
                        g_look.checked[k] = true;
                        if (k == kChecks - 1) FinishLook();
                    }
                }
            }
            const int64_t calm = g_calmSince.load(std::memory_order_relaxed);
            if (!g_look.running && calm != 0 && now - calm >= kCalmMs &&
                (g_restAt == 0 || now - g_restAt >= kRestAgainMs)) {
                NoteRest();
            }
        }
    }
    return 0;
}

void Start(const std::wstring& dir) {
    g_dir = dir;
    for (auto& t : g_tracked) t.store(0, std::memory_order_relaxed);
    pieces::Found fade;
    if (pieces::FindAll("combatfx probe", &kFade, 1, &fade)) {
        g_fadeRva.store(fade.data, std::memory_order_relaxed);
    }
    // The names, as the research read them: a check that this is the build it read.
    uint64_t name = 0;
    char text[24] = {};
    const bool named = Copy(Base() + kNames + kRadialBlurStrength * 8, &name, sizeof(name)) &&
                       Copy(static_cast<uintptr_t>(name), text, sizeof(text) - 1) &&
                       std::strcmp(text, "RADIAL_BLUR_STRENGTH") == 0;
    Log("combatfx probe: the visual settings' field %d is %s (names at game+0x%llX); the exe has no "
        "table from a field to its place in memory (the settings are data, read by name), so the "
        "radial blur's floats are looked for live: zero floats at rest that rise after a fight's "
        "start or L3 and are 0 again by +3 s, over fights",
        kRadialBlurStrength, named ? "RADIAL_BLUR_STRENGTH, as the research read it" : "NOT as the research read it",
        static_cast<unsigned long long>(kNames));
    g_pages = static_cast<PageMask*>(
        VirtualAlloc(nullptr, kMaxPages * sizeof(PageMask), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    g_cands = static_cast<Candidate*>(VirtualAlloc(nullptr, kMaxCandidates * sizeof(Candidate),
                                                   MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    if (!g_pages || !g_cands) {
        Log("combatfx probe: no room for the live finder (%llu MB): only the windows are written",
            static_cast<unsigned long long>(
                (kMaxPages * sizeof(PageMask) + kMaxCandidates * sizeof(Candidate)) >> 20));
    }
    g_thread = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr);
    if (!g_thread) Log("combatfx probe: its thread could not be made: nothing is written");
}

}  // namespace

void ReadSwitch(const std::wstring& dir) {
    const bool present =
        switches::SwitchOn(dir, L"combat_fx_probe.txt");
    const bool on = present && !crash::SafeMode();
    if (on && !g_started.exchange(true)) Start(dir);
    static bool last = false;
    if (on != last) {
        Log("combatfx probe: combat_fx_probe.txt %s", on
                ? "on (read only): each fight flag's rise and each L3 writes 1.5 s before to 2.5 s "
                  "after to combat_fx_probe_<n>.log"
                : (present ? "there, but not in safe mode" : "off"));
        last = on;
    }
    g_on.store(on, std::memory_order_relaxed);
}

void NoteImage(bool gameplay) {
    if (!g_on.load(std::memory_order_relaxed)) return;
    const int64_t now = NowMs();
    Record r;
    r.ms = now;
    r.frame = probe::FrameIndex();
    r.timeScale = blockhit::GameTimeScale();
    r.flag = roommove::GameFight();
    r.gameplay = gameplay;
    if (now - g_censusAt >= 100) {
        g_censusAt = now;
        debugtools::NearFoe foes[24];
        int everyone = 0;
        const int n = debugtools::NearFoes(foes, 24, &everyone);
        g_nearest = -1.0f;
        g_attacking = 0;
        for (int i = 0; i < n; ++i) {
            const float metres = std::hypot(foes[i].dx, foes[i].dy) / 100.0f;
            if (g_nearest < 0.0f || metres < g_nearest) g_nearest = metres;
            g_attacking += foes[i].attacking ? 1 : 0;
        }
    }
    r.nearest = g_nearest;
    r.attacking = g_attacking;
    const uint32_t fade = g_fadeRva.load(std::memory_order_relaxed);
    if (fade) r.fade = ReadFloat(Base() + fade + kFadeAlphaAt);
    for (int i = 0; i < kTracked; ++i) {
        const uintptr_t at = g_tracked[i].load(std::memory_order_relaxed);
        r.values[i] = at ? ReadFloat(at) : NAN;
    }
    r.gen = g_trackedGen.load(std::memory_order_relaxed);
    g_ring.Push(r);
    if (g_edge.Update(r.flag, now)) Trigger(now, Why::Flag);
    const int64_t l3 = g_l3.exchange(0, std::memory_order_relaxed);
    if (l3 != 0) Trigger(std::min(l3, now), Why::L3);
    // Calm play, for the rest: Jin's play, no fight flag, the game's time running as usual.
    const bool calm = gameplay && !r.flag && std::isfinite(r.timeScale) && r.timeScale > 0.95f &&
                      r.timeScale < 1.05f;
    if (!calm) {
        g_calmFrom = 0;
    } else if (g_calmFrom == 0) {
        g_calmFrom = now;
    }
    g_calmSince.store(g_calmFrom, std::memory_order_relaxed);
    Windows::Window w;
    if (g_windows.Update(now, &w)) {
        Done d;
        d.w = w;
        d.local = g_windowLocal;
        d.records = g_ring.Between(w.from, w.to);
        for (int i = 0; i < kTracked; ++i) d.tracked[i] = g_tracked[i].load(std::memory_order_relaxed);
        std::lock_guard lock(g_mutex);
        if (g_done.size() < 8) g_done.push_back(std::move(d));
    }
}

void OnL3() {
    if (!g_on.load(std::memory_order_relaxed)) return;
    g_l3.store(NowMs(), std::memory_order_relaxed);
}

void Remove() {
    g_on.store(false, std::memory_order_relaxed);
    g_stop.store(true, std::memory_order_relaxed);
    if (g_thread) {
        WaitForSingleObject(g_thread, 500);
        CloseHandle(g_thread);
        g_thread = nullptr;
    }
}

// The feature table's row (docs/FEATURE-BASE.md P2): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "combatfxprobe"; }
    std::wstring_view Switch() const override { return L"combat_fx_probe.txt"; }
    void ReadSwitch(const feature::SwitchView& v) override {
        combatfxprobe::ReadSwitch(v.Dir());
    }
    void OnImage(const feature::ImageCtx& c) override {
        combatfxprobe::NoteImage(c.gameplay);
    }
    void Remove() override {
        combatfxprobe::Remove();
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::combatfxprobe
