#include "game/StoryProbeGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "common/Log.h"
#include "game/GamePiecesGame.h"
#include "game/IntroHorde.h"  // kLocalHero
#include "game/StoryProbe.h"
#include "game/SystemicDump.h"

namespace tsv::storyprobe {
namespace {

namespace sd = systemicdump;

constexpr const char* kTag = "story probe";
constexpr uint64_t kPassMs = 1000;
constexpr uint32_t kMostWords = 65535;

// The pieces of the game's code it reads with, the systemic dump's own (SystemicDump.h).
enum Need : int {
    kGameObject, kIsTitleWorld, kPosition, kReady, kRows, kWordCount, kTasks, kNodes, kSlotCount,
    kStates, kNeedCount
};
constexpr sd::PieceId kFrom[kNeedCount] = {
    sd::kGameObject, sd::kIsTitleWorld, sd::kPosition,    sd::kGraphReadyRead, sd::kTaskRowState,
    sd::kTaskRowCount, sd::kTaskWords,  sd::kTaskNodes, sd::kTaskSlotCount,   sd::kTaskRawState};

pieces::Piece g_pieces[kNeedCount];
pieces::Found g_found[kNeedCount];
std::atomic<int> g_ready{-1};  // -1 not looked for, 0 missing, 1 every piece found
std::atomic<bool> g_on{false};
std::atomic<bool> g_safe{false};
uintptr_t g_base = 0, g_imageEnd = 0, g_graph = 0;

bool Copy(uintptr_t from, void* to, size_t bytes) {
    if (from < 0x10000) return false;
    __try {
        std::memcpy(to, reinterpret_cast<const void*>(from), bytes);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template <typename T>
T Get(uintptr_t from, T fallback = T{}) {
    T v{};
    return Copy(from, &v, sizeof(v)) ? v : fallback;
}

bool HeapLike(uintptr_t v) {
    return v >= 0x10000 && v < 0x00007FFFFFFFFFFFull && !(v >= g_base && v < g_imageEnd) &&
           (v & 7) == 0;
}

bool CallPosition(uintptr_t fn, uintptr_t object, float out[4]) {
    using Fn = float*(__fastcall*)(uintptr_t, float*);
    __try {
        reinterpret_cast<Fn>(fn)(object, out);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

std::mutex g_findMutex;

bool FindCode() {
    std::lock_guard lock(g_findMutex);
    if (g_ready.load(std::memory_order_relaxed) >= 0) {
        return g_ready.load(std::memory_order_relaxed) == 1;
    }
    g_base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(g_base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(g_base + dos->e_lfanew);
    g_imageEnd = g_base + nt->OptionalHeader.SizeOfImage;
    for (int i = 0; i < kNeedCount; ++i) g_pieces[i] = sd::kPieces[kFrom[i]];
    bool all = pieces::FindAll(kTag, g_pieces, kNeedCount, g_found);
    if (all) {
        sd::GraphGlobals g;
        g.tasks = g_found[kTasks].data;
        g.rows = g_found[kRows].data;
        g.nodes = g_found[kNodes].data;
        g.states = g_found[kStates].data;
        g.wordCount = g_found[kWordCount].data;
        g.slotCount = g_found[kSlotCount].data;
        g.ready = g_found[kReady].data;
        uint32_t graphRva = 0;
        all = sd::Consistent(g, &graphRva);
        if (all) g_graph = g_base + graphRva;
        else Log("%s: OFF: the task graph's globals do not agree", kTag);
    } else {
        Log("%s: OFF: a piece of the game's code is missing (another game build?)", kTag);
    }
    g_ready.store(all ? 1 : 0, std::memory_order_relaxed);
    return all;
}

// --- What the threads share -------------------------------------------------------------------

struct Snapshot {
    std::string why;
    std::string where;
    std::string csv;
};

std::mutex g_mutex;
std::vector<std::string> g_lines;      // change lines and notes (g_mutex)
std::vector<Snapshot> g_snapshots;     // g_mutex
std::atomic<bool> g_snapAsked{false};  // Ctrl+F8

// --- The game's thread ------------------------------------------------------------------------

std::vector<TaskState> g_last;
uint64_t g_startTick = 0, g_lastPass = 0;
bool g_keyWas = false;

bool ReadAll(std::vector<TaskState>* out) {
    const uintptr_t graph = g_graph;
    if (Get<int32_t>(graph + sd::kGraphReady) < 2) return false;
    const uint16_t words = Get<uint16_t>(graph + sd::kGraphWordCount);
    const uint16_t slots = Get<uint16_t>(graph + sd::kGraphSlotCount);
    const uintptr_t tasks = Get<uintptr_t>(graph + sd::kGraphTasks);
    const uintptr_t rows = Get<uintptr_t>(graph + sd::kGraphRows);
    const uintptr_t states = Get<uintptr_t>(graph + sd::kGraphStates);
    if (!words || words > kMostWords || !HeapLike(tasks) || !HeapLike(rows) || !HeapLike(states)) {
        return false;
    }
    out->assign(words, TaskState{});
    for (uint32_t w = 0; w < words; ++w) {
        const uintptr_t task = Get<uintptr_t>(tasks + w * 8ull);
        if (!HeapLike(task)) continue;
        TaskState& t = (*out)[w];
        t.id = Get<uint64_t>(task + sd::kTaskId);
        t.slot = Get<int16_t>(task + sd::kTaskSlot, -1);
        uint32_t raw = 0;
        if (Copy(rows + static_cast<uintptr_t>(w) * sd::kRowStride + sd::kRowState, &raw,
                 sizeof(raw))) {
            t.row = sd::RowState(raw);
        }
        if (t.slot >= 0 && t.slot < slots) {
            int32_t s = 0;
            if (Copy(states + static_cast<uintptr_t>(t.slot) * sd::kStateStride + sd::kStateField,
                     &s, sizeof(s))) {
                t.graph = s;
            }
        }
    }
    return true;
}

// A task's mission: up the nodes from its slot to the first of type 0, as +0x6D0820 walks.
uint64_t MissionOf(int16_t slot) {
    const uintptr_t graph = g_graph;
    const uint16_t slots = Get<uint16_t>(graph + sd::kGraphSlotCount);
    const uintptr_t nodes = Get<uintptr_t>(graph + sd::kGraphNodes);
    if (slot < 0 || slot >= slots || !HeapLike(nodes)) return 0;
    uintptr_t node = Get<uintptr_t>(nodes + static_cast<uintptr_t>(slot) * 8);
    for (int step = 0; step < sd::kMostMissionSteps && HeapLike(node); ++step) {
        if (Get<uint8_t>(node + sd::kNodeType, 1) == 0) return Get<uint64_t>(node);
        const int16_t parent = Get<int16_t>(node + sd::kNodeParent, -1);
        if (parent < 0 || parent >= slots) break;
        node = Get<uintptr_t>(nodes + static_cast<uintptr_t>(parent) * 8);
    }
    return 0;
}

Where Now(uint64_t now) {
    Where w;
    w.seconds = static_cast<double>(now - g_startTick) / 1000.0;
    w.title = Get<uint64_t>(g_base + g_found[kGameObject].data + sd::kWorldHash) ==
              sd::kTitleWorldHash;
    const uintptr_t jin = Get<uintptr_t>(g_base + horde::kLocalHero);
    float p[4] = {};
    if (HeapLike(jin) && CallPosition(g_base + g_found[kPosition].at, jin, p) &&
        std::isfinite(p[0]) && std::isfinite(p[1]) && std::isfinite(p[2])) {
        w.haveJin = true;
        std::memcpy(w.jin, p, sizeof(w.jin));
    }
    return w;
}

Snapshot Whole(const char* why, const std::vector<TaskState>& tasks, const Where& w) {
    Snapshot s;
    s.why = why;
    s.where = WhereText(w);
    s.csv.reserve(tasks.size() * 80 + 128);
    s.csv = kSnapshotHeader;
    for (size_t i = 0; i < tasks.size(); ++i) {
        if (!tasks[i].id) continue;
        s.csv += SnapshotRow(static_cast<uint32_t>(i), tasks[i], MissionOf(tasks[i].slot));
    }
    return s;
}

bool KeyPressed() {
    const bool down = (GetAsyncKeyState(VK_F8) & 0x8000) != 0 &&
                      (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    const bool edge = down && !g_keyWas;
    g_keyWas = down;
    return edge;
}

// --- The files --------------------------------------------------------------------------------

std::string ReadText(const std::wstring& path, bool* present) {
    std::ifstream file(path, std::ios::binary);
    *present = static_cast<bool>(file);
    if (!file) return {};
    return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

bool Exists(const std::wstring& path) {
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

int g_session = 0;   // story_probe_N.log for this run of the game
int g_nextCsv = 0;

}  // namespace

void NoteImage() {
    if (!g_on.load(std::memory_order_relaxed) || g_ready.load(std::memory_order_relaxed) != 1) {
        return;
    }
    const uint64_t now = GetTickCount64();
    if (!g_startTick) g_startTick = now;
    if (KeyPressed()) g_snapAsked.store(true, std::memory_order_relaxed);
    if (now - g_lastPass < kPassMs) return;
    g_lastPass = now;
    std::vector<TaskState> cur;
    if (!ReadAll(&cur)) return;
    const Where w = Now(now);
    std::vector<std::string> lines;
    std::vector<Snapshot> snaps;
    if (!SameGraph(g_last, cur)) {
        char b[160];
        std::snprintf(b, sizeof(b), "%s | a new task graph: %zu words, written whole\n",
                      WhereText(w).c_str(), cur.size());
        lines.push_back(b);
        snaps.push_back(Whole(g_last.empty() ? "first graph" : "new graph", cur, w));
    } else {
        size_t total = 0;
        const std::vector<Change> changes = Diff(g_last, cur, kMostChangeLines, &total);
        if (total > kMostChangeLines) {
            char b[160];
            std::snprintf(b, sizeof(b), "%s | %zu tasks changed at once: written whole\n",
                          WhereText(w).c_str(), total);
            lines.push_back(b);
            snaps.push_back(Whole("many changes", cur, w));
        } else {
            for (const Change& c : changes) lines.push_back(ChangeLine(c, MissionOf(c.after.slot), w));
        }
    }
    if (g_snapAsked.exchange(false, std::memory_order_relaxed)) {
        lines.push_back(WhereText(w) + " | Ctrl+F8: written whole\n");
        snaps.push_back(Whole("Ctrl+F8", cur, w));
    }
    g_last.swap(cur);
    if (lines.empty() && snaps.empty()) return;
    std::lock_guard lock(g_mutex);
    if (g_lines.size() < 20000) {
        for (std::string& l : lines) g_lines.push_back(std::move(l));
    }
    if (g_snapshots.size() < 4) {
        for (Snapshot& s : snaps) g_snapshots.push_back(std::move(s));
    }
}

void Start(bool safeMode) { g_safe.store(safeMode, std::memory_order_relaxed); }

void ReadSwitch(const std::wstring& dir) {
    const bool safeMode = g_safe.load(std::memory_order_relaxed);
    bool present = false;
    const std::string text = ReadText(dir + L"story.txt", &present);
    static std::string lastText = "?";
    static bool lastPresent = false;
    if (text != lastText || present != lastPresent) {
        int bad = 0;
        Settings s = Parse(text, present, &bad);
        if (safeMode) s.probe = false;
        if (s.probe) FindCode();
        const bool ok = g_ready.load(std::memory_order_relaxed) == 1;
        if (present || lastPresent) {
            Log("%s: story.txt %s, %d words not understood%s%s", kTag,
                s.probe ? "probe: every task's state once a second, its changes in "
                          "story_probe_N.log and each new graph in story_tasks_N.csv (Ctrl+F8: a "
                          "snapshot)"
                        : "off",
                bad, s.probe && !ok ? " (its code was NOT found: nothing is read)" : "",
                safeMode && present ? " (safe mode: off)" : "");
        }
        g_on.store(s.probe && ok, std::memory_order_relaxed);
        lastText = text;
        lastPresent = present;
    }
    std::vector<std::string> lines;
    std::vector<Snapshot> snaps;
    {
        std::lock_guard lock(g_mutex);
        lines.swap(g_lines);
        snaps.swap(g_snapshots);
    }
    if (lines.empty() && snaps.empty()) return;
    if (!g_session) {
        g_session = 1;
        while (g_session < 100000 &&
               Exists(dir + L"story_probe_" + std::to_wstring(g_session) + L".log")) {
            ++g_session;
        }
    }
    const std::wstring logName = dir + L"story_probe_" + std::to_wstring(g_session) + L".log";
    std::ofstream log(logName, std::ios::binary | std::ios::app);
    for (const std::string& l : lines) log << l;
    for (const Snapshot& s : snaps) {
        if (g_nextCsv == 0) {
            g_nextCsv = 1;
            while (g_nextCsv < 100000 &&
                   Exists(dir + L"story_tasks_" + std::to_wstring(g_nextCsv) + L".csv")) {
                ++g_nextCsv;
            }
        }
        const int n = g_nextCsv++;
        std::ofstream csv(dir + L"story_tasks_" + std::to_wstring(n) + L".csv",
                          std::ios::binary | std::ios::trunc);
        if (csv) csv << s.csv;
        if (log) log << s.where << " | snapshot story_tasks_" << n << ".csv (" << s.why << ")\n";
        Log("%s: story_tasks_%d.csv (%s) at %s%s", kTag, n, s.why.c_str(), s.where.c_str(),
            csv ? "" : " (could NOT be written)");
    }
    if (!log) Log("%s: story_probe_%d.log could NOT be written", kTag, g_session);
}

}  // namespace tsv::storyprobe
