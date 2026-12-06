#include "game/TaskDump.h"

#include <windows.h>

#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "common/Log.h"
#include "game/TaskDumpFormat.h"

namespace tsv::taskdump {
namespace {

uintptr_t Base() { return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)); }

uint64_t ImageSize() {
    const uintptr_t base = Base();
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    return nt->OptionalHeader.SizeOfImage;
}

// A read that tolerates bad pointers (the game's memory is only read).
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
bool Get(uintptr_t from, T* out) {
    return Copy(from, out, sizeof(T));
}

// Whole, or 16 bytes at a time up to the first that cannot be read.
uint32_t CopyHead(uintptr_t from, uint8_t* to, uint32_t bytes) {
    if (Copy(from, to, bytes)) return bytes;
    uint32_t got = 0;
    while (got < bytes && Copy(from + got, to + got, 16)) got += 16;
    return got;
}

struct Dump {
    const char* why = "";
    int ready = 0;
    int count = 0;
    uint64_t array = 0;
    uint64_t tick = 0;
    uint64_t vtable = 0;  // the graph's first qword
    uint64_t states = 0;  // [graph+0x30]
    uint8_t graph[kGraphBytes] = {};
    uint32_t graphReadable = 0;
    std::vector<TaskSnap> tasks;
};

std::atomic<bool> g_on{false};
std::atomic<bool> g_fileRequest{false};
std::mutex g_mutex;
std::unique_ptr<Dump> g_pending;  // copied on the game's thread, not written yet
Trigger g_trigger;                // the game's thread only

std::wstring g_dir;

void Write(const Dump& d) {
    int n = NextNumber([](int i) {
        const std::wstring path = g_dir + L"task_dump_" + std::to_wstring(i) + L".txt";
        return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
    });
    const std::wstring name = L"task_dump_" + std::to_wstring(n) + L".txt";
    FILE* file = _wfopen((g_dir + name).c_str(), L"wb");
    if (!file) {
        Log("taskdump: cannot write %ls (err=%d)", name.c_str(), errno);
        return;
    }
    const uint64_t base = Base(), size = ImageSize();
    int unreadable = 0, byState[3] = {}, otherState = 0;
    for (const TaskSnap& t : d.tasks) {
        if (t.readable < 0x58) {
            ++unreadable;
        } else if (t.stateReadable >= kStateField + 4) {
            const int s = StateOf(t.state);
            if (s >= 0 && s <= 2) {
                ++byState[s];
            } else {
                ++otherState;
            }
        }
    }
    const bool vtableOk = d.vtable == base + kGraphVtable;
    std::string out;
    char line[1024];
    std::snprintf(line, sizeof(line),
                  "# task_dump %d: %s; tick %llu ms; ready %d; tasks %d (unreadable %d); "
                  "states: %d unavailable, %d available, %d complete, %d other\n"
                  "# graph +0x%X, its vtable %s (+0x%X expected), task array [+0x%X] = 0x%llX, "
                  "state records [+0x%X] = 0x%llX, count +0x%X (int16), ready +0x%X\n"
                  "# each task: index +8, state = the low 4 bits (signed) of the dword at "
                  "[graph+0x30] + index*0x30 + 0x20 (read as the game's leaf query +0x6D9B30 "
                  "does, nothing called), parent +0x34, children [+0x36,+0x38), kids +0x24 "
                  "first + 0x22 count (into the word list [+0x33C9BC8]), flag +0x54, head = "
                  "its first qword (+0x.. when it points into the image)\n"
                  "# is_complete (the task's vtable +0x48): not called, not checked statically; "
                  "the graph's own state query above is used instead\n",
                  n, d.why, static_cast<unsigned long long>(d.tick), d.ready, d.count, unreadable,
                  byState[0], byState[1], byState[2], otherState, kGraph,
                  vtableOk ? "matches" : "DIFFERS", kGraphVtable, kTaskArray,
                  static_cast<unsigned long long>(d.array), kStates,
                  static_cast<unsigned long long>(d.states), kTaskCount, kReady);
    out = line;
    std::snprintf(line, sizeof(line), "graph +0x%X (%u bytes)\n", kGraph, d.graphReadable);
    out += line;
    HexLines(&out, d.graph, d.graphReadable);
    std::fwrite(out.data(), 1, out.size(), file);
    for (const TaskSnap& t : d.tasks) {
        out = FormatTask(t, base, size);
        std::fwrite(out.data(), 1, out.size(), file);
    }
    std::fclose(file);
    Log("taskdump: %d tasks (%d unreadable; %d unavailable, %d available, %d complete, %d other) "
        "to %ls (%s; ready %d; graph vtable %s)",
        d.count, unreadable, byState[0], byState[1], byState[2], otherState, name.c_str(), d.why,
        d.ready, vtableOk ? "as expected" : "NOT as expected: check the offsets");
}

}  // namespace

void ReadSwitch(const std::wstring& dir) {
    static bool first = true;
    static FILETIME lastWrite{};
    WIN32_FILE_ATTRIBUTE_DATA data{};
    const bool there =
        GetFileAttributesExW((dir + L"task_dump.txt").c_str(), GetFileExInfoStandard, &data) != 0;
    if (first) {
        first = false;
        g_dir = dir;
        if (there) {
            lastWrite = data.ftLastWriteTime;
            g_on.store(true, std::memory_order_release);
            Log("taskdump: ON (task_dump.txt): the task graph is copied to task_dump_<n>.txt "
                "once it is ready after each load, and again each time task_dump.txt is saved "
                "(read-only)");
        }
    }
    if (!g_on.load(std::memory_order_acquire)) return;
    if (there && CompareFileTime(&data.ftLastWriteTime, &lastWrite) != 0) {
        lastWrite = data.ftLastWriteTime;
        g_fileRequest.store(true, std::memory_order_release);
        Log("taskdump: task_dump.txt saved again: a dump at the next ready frame");
    }
    std::unique_ptr<Dump> dump;
    {
        std::lock_guard lock(g_mutex);
        dump = std::move(g_pending);
    }
    if (dump) Write(*dump);
}

void Tick() {
    if (!g_on.load(std::memory_order_relaxed)) return;
    const uintptr_t base = Base();
    int ready = 0;
    uint64_t array = 0;
    int16_t count = 0;
    if (!Get(base + kReady, &ready) || !Get(base + kTaskArray, &array) ||
        !Get(base + kTaskCount, &count)) {
        return;
    }
    {
        std::lock_guard lock(g_mutex);
        if (g_pending) return;  // the last one is still being written (the trigger waits)
    }
    if (g_fileRequest.exchange(false, std::memory_order_acq_rel)) g_trigger.fileDue = true;
    const char* why = g_trigger.Update(GetTickCount64(), ready, array, count);
    if (!why) return;
    auto dump = std::make_unique<Dump>();
    dump->why = why;
    dump->ready = ready;
    dump->count = count;
    dump->array = array;
    dump->tick = GetTickCount64();
    dump->graphReadable = CopyHead(base + kGraph, dump->graph, kGraphBytes);
    uint64_t vtable = 0, states = 0;
    Get(base + kGraph, &vtable);
    Get(base + kStates, &states);
    dump->vtable = vtable;
    dump->states = states;
    dump->tasks.resize(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i) {
        TaskSnap& t = dump->tasks[static_cast<size_t>(i)];
        t.slot = i;
        uint64_t task = 0;
        if (!Get(static_cast<uintptr_t>(array) + static_cast<uintptr_t>(i) * 8, &task)) continue;
        t.address = task;
        t.readable = CopyHead(static_cast<uintptr_t>(task), t.bytes, kTaskBytes);
        const int16_t index = Field<int16_t>(t, 0x8);
        if (states && t.readable >= 0x10 && index >= 0 && index < count) {
            t.stateReadable = CopyHead(static_cast<uintptr_t>(states) +
                                           static_cast<uintptr_t>(index) * kStateBytes,
                                       t.state, kStateBytes);
        }
    }
    std::lock_guard lock(g_mutex);
    g_pending = std::move(dump);
}

}  // namespace tsv::taskdump
