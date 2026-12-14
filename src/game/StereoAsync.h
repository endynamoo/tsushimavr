#pragma once

// Native stereo, the two eyes' work in parallel instead of in series (ns-async, 2026-12-14,
// docs/NATIVE-STEREO.md B13-async). The owner: "Build it async. We need all the optimization we
// can get." Pure parts here, tested in tests/stereo_async_selftest.cpp; the hooks are in
// StereoAsyncGame.cpp. Every address was read in our own exe (v1053.9.1110.1020, static
// disassembly of a read-only copy) and is checked by its bytes at start.
//
// The game's job system [static]:
// - Two job queues (0x58 bytes each at +0x1ED0F60: a critical section, a condition variable,
//   an init byte +0x30, the first batch +0x38, the last +0x40, the sleepers +0x48), each with its
//   own worker threads (+0x577360 makes them: the cores - 1, at least 4, at most 10, for each
//   queue). A batch: state +0x0, entries +0x4, next entry +0x8, its queue +0xC, entries left
//   +0x10, entries of 0x18 bytes from +0x28 (state, function, argument).
// - The worker's loop (+0x577050) takes the next entry of its queue's first batch and runs it.
// - +0x576E30 (TryPop: queue, &batch, a batch or null) takes one entry without waiting, or none;
//   +0x577310 (RunEntry: entry, batch) runs it and counts it done (and signals the batch's event
//   when it was its last). The game's own thread uses both while it waits in step 43 (+0x748B40,
//   +0x748B90..+0x748BB5: queue 1), and +0x577510 (a batch's wait) runs entries of the batch's
//   queue the same way: the game's thread running queue jobs is the game's own design.
// - The render's jobs (the scheduler +0x1A1F850's contexts, +0x4DA180): a batch on queue 1
//   (+0x4DA1C7 `mov dword [rax+0xC], 1`) of entries +0x4DABF0 (a context's job, which counts
//   jobs done +0x2B5C64 when it ends, +0x4DAC02, and wakes the step 46 wait when done = made,
//   +0x4DA310).
// - Step 46 (+0x4DBAA0, the scheduler's wait) is the only wait in the render half that does
//   NOT help: it sleeps on the condition variable (SleepConditionVariableCS, 1 ms, +0x4DBB03)
//   until jobs done = jobs made. The B13 lines measured it at 1.2-2.5 ms a render.
//
// jobs_help= (live): at step 46's entry, while jobs made != jobs done, the game's thread takes
// entries of queue 1 (TryPop) and runs them (RunEntry), exactly as step 43 does; when the queue
// is empty (every remaining job already running on a worker) or after kHelpMostMs of helping in
// one wait, the game's own wait runs as before. Nothing else changes: the same jobs, the same
// counts, the same wait at the end.
//   jobs_help=0       as the game (the default)
//   jobs_help=right   only in the second render (the right eye)
//   jobs_help=1       in both renders' step 46 (also `both`, `on`)
//
// gather_log=1 (read at start; hooks only then): step 42 (renderables, +0x59FBC0, 5-6.5 ms a
// render, the slowest call of the second render) timed by its parts on the game's thread, each
// eye on its own: the scene modules' gathers (`call [rax]` on each module of the lists
// game+0x1EA30 and game+0x1EA18, by the module's vtable), the particles' gather (+0x74A340),
// the finish (+0x9B4E60, +0x74D370, the views' jobs +0x9B7CB0) and the tail. A line every 10 s:
// `sync stereo: B13-async gather 10 s:`. It says which module to take on next (option b).

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <string>

#include "game/SyncStereo.h"

namespace tsv::syncstereo::nsasync {

// --- The words ---------------------------------------------------------------------------------

enum class Help : uint8_t { None, Right, Both };

struct Words {
    Help help = Help::None;
    bool gatherLog = false;  // read at start only
};

inline const char* HelpName(Help h) {
    switch (h) {
        case Help::Right: return "right";
        case Help::Both: return "1";
        default: return "0";
    }
}

inline std::string AsyncLower(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

// The words of native_stereo.txt this module reads ('#' starts a comment, `key=value` or
// `key value`, the last line wins, unknown values leave the word as it was).
inline Words ParseWords(bool there, const std::string& text) {
    Words w;
    if (!there) return w;
    size_t at = 0;
    while (at <= text.size()) {
        size_t end = text.find_first_of("\r\n", at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        const size_t first = line.find_first_not_of(" \t");
        if (first != std::string::npos) {
            line = AsyncLower(line.substr(first));
            line.resize(line.find_last_not_of(" \t") + 1);
            std::string key = line, value;
            const size_t split = line.find_first_of("= \t");
            if (split != std::string::npos) {
                key = line.substr(0, split);
                const size_t from = line.find_first_not_of("= \t", split);
                value = from == std::string::npos ? std::string() : line.substr(from);
            }
            const bool yes = value == "1" || value == "on" || value == "yes" || value == "both";
            const bool no = value == "0" || value == "off" || value == "no" || value == "none";
            if (key == "jobs_help") {
                if (value == "right") w.help = Help::Right;
                else if (yes) w.help = Help::Both;
                else if (no) w.help = Help::None;
            } else if (key == "gather_log") {
                if (yes) w.gatherLog = true;
                else if (no) w.gatherLog = false;
            }
        }
        if (end == text.size()) break;
    }
    return w;
}

// Whether step 46's wait helps now: the word, and which render runs (the second or not).
inline bool HelpsNow(Help h, bool inSecondRender) {
    return h == Help::Both || (h == Help::Right && inSecondRender);
}

// The longest one wait keeps taking new jobs (it finishes the one it took). The game's own wait
// runs after it; this only bounds a run of jobs that were not the render's.
inline constexpr double kHelpMostMs = 8.0;
// And the most jobs one wait takes.
inline constexpr int kHelpMostJobs = 4096;

// Whether to take one more job: the render's jobs are not all done, the queue gave one last
// time, and neither bound is reached.
inline bool TakeAnother(uint32_t made, uint32_t done, int taken, double helpedMs) {
    return made != done && taken < kHelpMostJobs && helpedMs < kHelpMostMs;
}

// --- The places ---------------------------------------------------------------------------------

inline constexpr uint32_t kQueues = 0x1ED0F60;       // two job queues, 0x58 bytes each
inline constexpr uint32_t kRenderQueue = 1;          // the scheduler's batches go here
inline constexpr uint32_t kWaitJobs = 0x4DBAA0;      // step 46: the scheduler's wait (the hook)
inline constexpr uint32_t kTryPop = 0x576E30;        // (queue, &batch, batch or 0) -> entry or 0
inline constexpr uint32_t kRunEntry = 0x577310;      // (entry, batch)
inline constexpr uint32_t kStep43Help = 0x748B90;    // the game's own help loop in step 43
inline constexpr uint32_t kSchedulerBatch = 0x4DA1C7;  // its batch put on queue 1
inline constexpr uint32_t kContextJob = 0x4DABF0;    // a context's job (the batch's entries)

struct HelpPiece {
    uint32_t rva;
    const char* pattern;
};

// The job help's bytes: the wait's head (it reads jobs made at +0x2B5C60), TryPop's and
// RunEntry's heads, the game's own help in step 43 (TryPop with queue 1, then RunEntry with the
// batch it gave), the scheduler's batch on queue 1 with its context job.
inline constexpr HelpPiece kHelpPieces[] = {
    {kWaitJobs, "48 89 5C 24 10 57 48 83 EC 20 8B 91 60 5C 2B 00 48 8B F9 8B 81 64 5C 2B 00"},
    {kTryPop, "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 48 63 C1 49 8B F8 48 6B D8 58"},
    {kRunEntry, "48 89 5C 24 10 57 48 83 EC 20 48 8B D9 48 8B FA 48 8B 49 10 FF 53 08"},
    {kStep43Help, "45 33 C0 4C 89 7D 6F 48 8D 55 6F 41 8D 48 01 E8 ?? ?? ?? ?? 48 85 C0 74 0C 48 8B "
                  "55 6F 48 8B C8 E8"},
    {kSchedulerBatch, "C7 40 0C 01 00 00 00"},
    {0x4DA1E4, "4C 8D 15 ?? ?? ?? ??"},
};

// The target of a rel32 at `dispAt` whose instruction ends at `end`; 0 if not readable.
template <typename Fetch>
uint32_t Rel32Target(uint32_t dispAt, uint32_t end, Fetch&& fetch) {
    const uint8_t* p = fetch(dispAt, 4);
    if (!p) return 0;
    int32_t d = 0;
    std::memcpy(&d, p, 4);
    return static_cast<uint32_t>(static_cast<int64_t>(end) + d);
}

// All of the job help's places as written, and the links between them: step 43's two calls go
// to TryPop and RunEntry, the scheduler's batch entries are the context job.
template <typename Fetch>
bool HelpFound(Fetch&& fetch, const char** why) {
    for (const HelpPiece& p : kHelpPieces) {
        const size_t n = PatternSize(p.pattern);
        if (!n || !Matches(fetch(p.rva, n), p.pattern)) {
            if (why) *why = "a place's bytes";
            return false;
        }
    }
    if (Rel32Target(kStep43Help + 0x10, kStep43Help + 0x14, fetch) != kTryPop ||
        Rel32Target(kStep43Help + 0x21, kStep43Help + 0x25, fetch) != kRunEntry) {
        if (why) *why = "step 43's help does not call TryPop and RunEntry";
        return false;
    }
    if (Rel32Target(0x4DA1E7, 0x4DA1EB, fetch) != kContextJob) {
        if (why) *why = "the scheduler's batch is not of context jobs";
        return false;
    }
    if (why) *why = "";
    return true;
}

// The gather's marks inside step 42 (+0x59FBC0). Each mark ends the part before it (the time
// since the mark before), and starts its own part. A module mark's part is the module's gather,
// keyed by its vtable.
enum class MarkKind : uint8_t { Start, Module, Part, End };

struct Mark {
    uint32_t rva;
    uint8_t len;      // the instruction(s) the hook moves (only whole instructions, nothing
                      // jumps inside them)
    MarkKind kind;
    uint8_t reg;      // Module: the register holding the module (1 rcx, 6 rsi, 14 r14)
    const char* pattern;
    const char* part;  // the name of the part it starts (Start, Part)
};

inline constexpr Mark kMarks[] = {
    {0x59FBC0, 5, MarkKind::Start, 0, "40 55 53 56 57", "start (its context, +0x9B32C0)"},
    {0x5A0058, 8, MarkKind::Module, 14, "49 8B 06 48 8D 54 24 60", nullptr},  // +0x1EA18 (byte +0x80F08)
    {0x5A035E, 8, MarkKind::Module, 6, "48 8B 06 48 8D 54 24 60", nullptr},  // the list +0x1EA18
    {0x5A043F, 5, MarkKind::Module, 1, "48 8B 01 FF 10", nullptr},           // the list +0x1EA30
    {0x5A0487, 5, MarkKind::Part, 0, "48 8B 74 24 20", "the 4 lists +0x651C60 and particles +0x74A340"},
    {0x5A052F, 5, MarkKind::Module, 1, "48 8B 01 FF 10", nullptr},           // the list +0x1EA18
    {0x5A00BB, 5, MarkKind::Part, 0, "48 8D 54 24 60", "particles +0x74A340"},
    {0x5A00CC, 5, MarkKind::Part, 0, "48 8B 74 24 20", "finish +0x9B4E60 and the views' jobs +0x9B7CB0"},
    {0x5A0192, 6, MarkKind::Part, 0, "8B 05 BC F9 92 01", "tail (+0x576610 .. +0x6A4960)"},
    {0x5A0278, 8, MarkKind::End, 0, "4C 8B BC 24 58 04 00 00", nullptr},
};
inline constexpr int kMarkCount = static_cast<int>(std::size(kMarks));

template <typename Fetch>
bool MarkFound(const Mark& m, Fetch&& fetch) {
    const size_t n = PatternSize(m.pattern);
    return n == m.len && Matches(fetch(m.rva, n), m.pattern);
}

// --- The gather's clock --------------------------------------------------------------------------

// The parts of step 42 for one eye, summed over 10 s. A key is a module's vtable RVA, or a
// named part (kPartKey + its mark's index).
inline constexpr uint32_t kPartKey = 0xFFFFFF00u;
inline constexpr int kMostKeys = 64;

struct GatherClock {
    uint32_t keys[kMostKeys] = {};
    int64_t ticks[kMostKeys] = {};
    uint32_t runs[kMostKeys] = {};
    int count = 0;
    uint64_t lost = 0;      // parts with no room left
    uint64_t gathers = 0;   // step 42 ran (start to end)
    int64_t total = 0;      // their whole time
    // The open part (the game's thread).
    uint32_t openKey = 0;
    int64_t openAt = 0;
    bool open = false;
    int64_t startAt = 0;
    bool started = false;

    void Add(uint32_t key, int64_t t) {
        if (t < 0) return;
        for (int i = 0; i < count; ++i) {
            if (keys[i] == key) {
                ticks[i] += t;
                ++runs[i];
                return;
            }
        }
        if (count >= kMostKeys) {
            ++lost;
            return;
        }
        keys[count] = key;
        ticks[count] = t;
        runs[count] = 1;
        ++count;
    }
    // A mark at `now`: the open part ends; `key` opens (none for the end).
    void At(MarkKind kind, uint32_t key, int64_t now) {
        if (kind == MarkKind::Start) {
            open = false;
            started = true;
            startAt = now;
        }
        if (!started) return;  // a mark outside a gather we saw start
        if (open) Add(openKey, now - openAt);
        if (kind == MarkKind::End) {
            open = false;
            started = false;
            ++gathers;
            total += now - startAt;
            return;
        }
        open = true;
        openKey = key;
        openAt = now;
    }
    void Clear() {
        const bool s = started, o = open;
        const int64_t sa = startAt, oa = openAt;
        const uint32_t ok = openKey;
        *this = GatherClock{};
        started = s;
        open = o;
        startAt = sa;
        openAt = oa;
        openKey = ok;
    }
};

// The `n` keys with the most time (largest first; ties by the first seen), as indexes.
inline int TopKeys(const GatherClock& c, int n, int* out) {
    int all[kMostKeys];
    for (int i = 0; i < c.count; ++i) all[i] = i;
    std::stable_sort(all, all + c.count, [&c](int a, int b) { return c.ticks[a] > c.ticks[b]; });
    const int m = std::min(n, c.count);
    for (int i = 0; i < m; ++i) out[i] = all[i];
    return m < 0 ? 0 : m;
}

// --- The help's counts ---------------------------------------------------------------------------

struct HelpWindow {
    uint64_t waits = 0;        // step 46 entered with jobs not all done (the word on)
    uint64_t helped = 0;       // of them, with at least one job taken
    uint64_t jobs = 0;         // jobs taken and run on the game's thread
    uint64_t bounded = 0;      // waits that stopped taking at a bound
    int64_t ticks = 0;         // time in those jobs
    int64_t worstJob = 0;      // the longest one
    uint64_t alreadyDone = 0;  // step 46 entered with nothing to wait for
    void Clear() { *this = HelpWindow{}; }
};

}  // namespace tsv::syncstereo::nsasync
