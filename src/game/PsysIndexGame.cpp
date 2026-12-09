#include "game/PsysIndexGame.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "game/EffectCatalogue.h"

namespace tsv::psysindex {
namespace {

constexpr int kRoom = 1 << 17;             // index entries (a scan's psys, by name)
constexpr int kMostScans = 4;              // a session's scans (the first and rescans)
constexpr size_t kChunk = 4u << 20;        // words read under one guard
constexpr uint64_t kMostBytes = 96ull << 30;  // a pass's bound
constexpr DWORD kMostPassMs = 60000;          // a pass's time bound
constexpr int kMostTables = 8;             // tables chased to their owner
constexpr int kMostChaseHits = 8;          // hits kept per value in the owner chase
constexpr int kMostRows = 4096;
// The prefab chain the game reads: object +0x28 data, data +0x30 holder, holder[0] table,
// table +0x30 rows, +0x38 count (+0xCEFC76, +0x9D4D7F).
constexpr uintptr_t kObjData = 0x28, kDataTables = 0x30, kTableRows = 0x30, kTableCount = 0x38;
constexpr uintptr_t kParent = 0x38;

std::mutex g_lock;          // g_wanted, g_scans, g_state changes
Wanted g_wanted;            // the names wanted (the next scan's)
bool g_wantedNew = false;   // wanted since the last scan began
int g_scans = 0;
std::atomic<State> g_state{State::Idle};
std::atomic<Index*> g_index{nullptr};  // the last scan's (never freed: readers may hold it)
uintptr_t g_imageLo = 0, g_imageHi = 0;

// A guarded read that first asks VirtualQuery: never a guard page (another thread's stack).
bool Read(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000 || address > 0x7FFFFFFFFFFFull) return false;
    MEMORY_BASIC_INFORMATION m;
    if (VirtualQuery(reinterpret_cast<const void*>(address), &m, sizeof(m)) != sizeof(m)) return false;
    const uintptr_t end = reinterpret_cast<uintptr_t>(m.BaseAddress) + m.RegionSize;
    if (address + size > end || m.State != MEM_COMMIT ||
        (m.Protect & (PAGE_GUARD | PAGE_NOACCESS | PAGE_NOCACHE | PAGE_WRITECOMBINE)) ||
        !(m.Protect & (PAGE_READWRITE | PAGE_READONLY | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE |
                       PAGE_EXECUTE_READ | PAGE_EXECUTE_WRITECOPY))) {
        return false;
    }
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template <typename T>
bool ReadValue(uintptr_t address, T* out) {
    return Read(address, out, sizeof(T));
}

bool ReadRow(uintptr_t address, uint64_t* hash, uint64_t* holder) {
    uint64_t row[2] = {};
    if (!Read(address, row, sizeof(row))) return false;
    *hash = row[0];
    *holder = row[1];
    return true;
}

bool InImage(uint64_t v) { return v >= g_imageLo && v < g_imageHi; }

// A row's resource when `holder` holds a psys: the resource, else 0 (`*kind` what was there).
uintptr_t RowPsys(uint64_t holder, int32_t* kind, uintptr_t* vtable) {
    *kind = 0;
    uintptr_t res = 0;
    if (holder < 0x10000 || !ReadValue(static_cast<uintptr_t>(holder), &res) || res < 0x10000) return 0;
    if (!ReadValue(res + kResKind, kind) || !ReadValue(res, vtable)) return 0;
    return *kind == kPsysKind && InImage(*vtable) ? res : 0;
}

// --- The first pass: rows of wanted names, and every psys by its own name -----------------------

struct RowHit {
    uint64_t hash;
    uintptr_t row, holder, res;
    int32_t kind;
};
constexpr int kMostRowHits = 64;

struct NameSink {
    Index* index = nullptr;
    uintptr_t floor = 0;  // a chunk's overlap: hits below it were seen
    RowHit rowHits[kMostRowHits] = {};
    int rowHitCount = 0;
    int nonPsysRows = 0;  // a wanted hash whose next word held no psys (most are not rows)
    int selves = 0;
    uintptr_t vtables[16] = {};
    int vtableCounts[16] = {};

    bool InImage(uint64_t v) const { return v >= g_imageLo && v < g_imageHi; }
    void Self(uintptr_t res, uint64_t vt, uint64_t name) {
        ++selves;
        for (int i = 0; i < 16; ++i) {
            if (vtables[i] == vt || !vtables[i]) {
                vtables[i] = static_cast<uintptr_t>(vt);
                ++vtableCounts[i];
                break;
            }
        }
        Entry e;
        e.hash = name;
        e.res = res;
        e.vtable = static_cast<uintptr_t>(vt);
        e.way = Way::Self;
        index->Add(e);
    }
    void Hit(uintptr_t at, uint64_t hash, uint64_t next) {
        if (at < floor) return;
        int32_t kind = 0;
        uintptr_t vt = 0;
        const uintptr_t res = RowPsys(next, &kind, &vt);
        if (rowHitCount < kMostRowHits && (res || kind != 0)) {
            rowHits[rowHitCount++] = RowHit{hash, at, static_cast<uintptr_t>(next), res, kind};
        }
        if (!res) {
            ++nonPsysRows;
            return;
        }
        uint64_t own = 0;
        Entry e;
        e.hash = hash;
        e.res = res;
        e.vtable = vt;
        e.row = at;
        e.holder = static_cast<uintptr_t>(next);
        e.way = Way::Row;
        e.agrees = ReadValue(res + kResName, &own) && own == hash;
        index->Add(e);
    }
};

// --- The owner chase: pointers to a found table, its holder, its data, its object ------------------

struct PointerSink {
    const Wanted* values = nullptr;
    uintptr_t floor = 0;
    uintptr_t hits[kMostWanted][kMostChaseHits] = {};
    int counts[kMostWanted] = {};
    bool InImage(uint64_t) const { return false; }
    void Self(uintptr_t, uint64_t, uint64_t) {}
    void Hit(uintptr_t at, uint64_t value, uint64_t) {
        if (at < floor) return;
        for (int i = 0; i < values->count; ++i) {
            if (values->values[i] == value && counts[i] < kMostChaseHits) {
                hits[i][counts[i]++] = at;
                return;
            }
        }
    }
};

// One chunk under a guard (no C++ objects here: __try). False if it faulted.
template <typename Sink>
bool ScanChunk(const uint64_t* q, size_t n, uintptr_t at, const Wanted* wanted, bool selves, Sink* sink) {
    __try {
        ScanWords(q, n, at, wanted, selves, *sink);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Scannable(const MEMORY_BASIC_INFORMATION& m) {
    if (m.State != MEM_COMMIT || m.Type == MEM_IMAGE) return false;
    const DWORD p = m.Protect;
    if (p & (PAGE_GUARD | PAGE_NOCACHE | PAGE_WRITECOMBINE | PAGE_NOACCESS)) return false;
    return (p & (PAGE_READWRITE | PAGE_READONLY | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE)) != 0;
}

struct PassStats {
    uint64_t bytes = 0;
    int regions = 0;
    int faults = 0;
    DWORD ms = 0;
    bool cut = false;  // stopped by a bound
};

// Every readable private or mapped region of the process, `skip` left out.
template <typename Sink>
PassStats Pass(const Wanted* wanted, bool selves, Sink* sink, uintptr_t skipLo, uintptr_t skipHi) {
    PassStats st;
    const DWORD start = GetTickCount();
    uintptr_t at = 0x10000;
    MEMORY_BASIC_INFORMATION m;
    while (at < 0x7FFFFFFF0000ull && VirtualQuery(reinterpret_cast<void*>(at), &m, sizeof(m)) == sizeof(m)) {
        const uintptr_t lo = reinterpret_cast<uintptr_t>(m.BaseAddress);
        const uintptr_t hi = lo + m.RegionSize;
        if (hi <= at) break;
        at = hi;
        if (!Scannable(m) || (lo < skipHi && hi > skipLo)) continue;
        ++st.regions;
        for (uintptr_t c = lo; c < hi; c += kChunk) {
            // Three words of the chunk before (a resource's vtable two words before its kind).
            const uintptr_t from = c > lo ? c - 24 : c;
            const uintptr_t to = (hi - c > kChunk) ? c + kChunk : hi;
            sink->floor = c;
            if (!ScanChunk(reinterpret_cast<const uint64_t*>(from), (to - from) / 8, from, wanted, selves, sink)) {
                ++st.faults;
            }
            st.bytes += to - c;
        }
        st.ms = GetTickCount() - start;
        if (st.bytes > kMostBytes || st.ms > kMostPassMs) {
            st.cut = true;
            break;
        }
    }
    st.ms = GetTickCount() - start;
    return st;
}

// The tables the rows found are in, chased to the object that owns each (logged only).
void ChaseOwners(const NameSink& names, uintptr_t skipLo, uintptr_t skipHi) {
    uintptr_t starts[kMostTables] = {};
    int counts[kMostTables] = {};
    int n = 0;
    for (int i = 0; i < names.rowHitCount && n < kMostTables; ++i) {
        const RowHit& h = names.rowHits[i];
        if (!h.res) continue;
        int index = 0;
        const uintptr_t start = RowsStart(h.row, h.hash, kMostRows, ReadRow, &index);
        bool seen = false;
        for (int k = 0; k < n; ++k) seen = seen || starts[k] == start;
        if (seen) continue;
        starts[n] = start;
        counts[n] = RowsCount(start, kMostRows, ReadRow);
        const char* name = fxcat::NameOf(h.hash);
        Log("psys index: the table holding %016llX (%s): rows from %llX, row %d of %d",
            static_cast<unsigned long long>(h.hash), name ? name : "no name known",
            static_cast<unsigned long long>(start), index, counts[n]);
        ++n;
    }
    if (n == 0) return;
    // Pass 1: the table (a word equal to the rows' start, the count after it).
    // Pass 2: the table's holder (a word equal to the table). Pass 3: the prefab data (its +0x30
    // the holder). Pass 4: the object (its +0x28 the data).
    static const char* const kSteps[] = {"table (its +0x30 the rows)", "holder (its first word the table)",
                                         "data (its +0x30 the holder)", "object (its +0x28 the data)"};
    static const uintptr_t kBack[] = {kTableRows, 0, kDataTables, kObjData};
    uintptr_t current[kMostWanted] = {};
    int currentCount = 0;
    for (int i = 0; i < n; ++i) current[currentCount++] = starts[i];
    for (int step = 0; step < 4 && currentCount > 0; ++step) {
        Wanted* values = new Wanted;
        for (int i = 0; i < currentCount; ++i) values->Add(current[i]);
        PointerSink* sink = new PointerSink;
        sink->values = values;
        const PassStats st = Pass(values, false, sink, skipLo, skipHi);
        int next = 0;
        uintptr_t found[kMostWanted] = {};
        for (int i = 0; i < values->count; ++i) {
            for (int k = 0; k < sink->counts[i]; ++k) {
                const uintptr_t object = sink->hits[i][k] - kBack[step];
                if (step == 0) {
                    // A table's count after its rows (the walk's count may stop short of it).
                    int32_t count = 0;
                    if (!ReadValue(object + kTableCount, &count) || count <= 0 || count > (1 << 16)) continue;
                    Log("psys index: owner chase 1: the table %llX holds %d row(s)",
                        static_cast<unsigned long long>(object), count);
                }
                uintptr_t vt = 0, parent = 0;
                ReadValue(object, &vt);
                ReadValue(object + kParent, &parent);
                Log("psys index: owner chase %d (%s): %llX -> %llX (vt %s+0x%llX, +0x38 %llX)", step + 1,
                    kSteps[step], static_cast<unsigned long long>(values->values[i]),
                    static_cast<unsigned long long>(object), InImage(vt) ? "exe" : "not the exe ",
                    static_cast<unsigned long long>(InImage(vt) ? vt - g_imageLo : vt),
                    static_cast<unsigned long long>(parent));
                if (next < kMostWanted) found[next++] = object;
            }
        }
        Log("psys index: owner chase %d (%s): %d found (%llu MB, %d region(s), %lu ms%s)", step + 1,
            kSteps[step], next, static_cast<unsigned long long>(st.bytes >> 20), st.regions,
            static_cast<unsigned long>(st.ms), st.cut ? ", CUT by its bound" : "");
        delete sink;
        delete values;
        currentCount = next;
        for (int i = 0; i < next; ++i) current[i] = found[i];
    }
}

DWORD WINAPI ScanThread(void*) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    Wanted* wanted = new Wanted;
    {
        std::lock_guard lock(g_lock);
        *wanted = g_wanted;
        g_wantedNew = false;
    }
    Index* index = new Index;
    index->entries = static_cast<Entry*>(VirtualAlloc(nullptr, sizeof(Entry) * kRoom, MEM_COMMIT | MEM_RESERVE,
                                                      PAGE_READWRITE));
    index->room = index->entries ? kRoom : 0;
    const uintptr_t skipLo = reinterpret_cast<uintptr_t>(index->entries);
    const uintptr_t skipHi = skipLo + sizeof(Entry) * kRoom;
    NameSink* sink = new NameSink;
    sink->index = index;
    const PassStats st = Pass(wanted, true, sink, skipLo, skipHi);
    index->Sort();
    Log("psys index: scan %d: %llu MB in %d region(s), %lu ms%s, %d fault(s); %d psys by their own name "
        "(%d distinct), %d wanted name(s), %d table row(s) holding a psys, %d other hit(s)%s",
        g_scans, static_cast<unsigned long long>(st.bytes >> 20), st.regions, static_cast<unsigned long>(st.ms),
        st.cut ? " (CUT by its bound)" : "", st.faults, sink->selves, index->count, wanted->count,
        [&] {
            int rows = 0;
            for (int i = 0; i < sink->rowHitCount; ++i) rows += sink->rowHits[i].res ? 1 : 0;
            return rows;
        }(),
        sink->nonPsysRows, index->dropped ? " (the index is FULL: some dropped)" : "");
    for (int i = 0; i < 16 && sink->vtables[i]; ++i) {
        Log("psys index: psys vtable exe+0x%llX: %d resource(s)",
            static_cast<unsigned long long>(sink->vtables[i] - g_imageLo), sink->vtableCounts[i]);
    }
    for (int i = 0; i < sink->rowHitCount; ++i) {
        const RowHit& h = sink->rowHits[i];
        const char* name = fxcat::NameOf(h.hash);
        uint64_t own = 0;
        const bool agrees = h.res && ReadValue(h.res + kResName, &own) && own == h.hash;
        Log("psys index: row %016llX (%s) at %llX: holder %llX, resource %llX, kind 0x%X%s%s",
            static_cast<unsigned long long>(h.hash), name ? name : "no name known",
            static_cast<unsigned long long>(h.row), static_cast<unsigned long long>(h.holder),
            static_cast<unsigned long long>(h.res), static_cast<unsigned>(h.kind),
            h.res ? ": a PSYS" : ": not a psys", h.res ? (agrees ? " (its own name at +0x18 agrees)"
                                                                 : " (its +0x18 is not the name)")
                                                       : "");
    }
    // The catalogue's names: which the index has.
    int known = 0;
    for (int e = 0; e < fxcat::kCount; ++e) {
        const fxcat::Entry* entry = fxcat::At(e);
        for (int k = 0; k < fxcat::kMostNames && entry->names[k]; ++k) {
            const Entry* f = index->Find(fxcat::NameHash(entry->names[k]));
            if (!f) continue;
            ++known;
            Log("psys index: `%s` (%s): psys %llX by %s%s, %d cop%s", entry->names[k], entry->word,
                static_cast<unsigned long long>(f->res), WayName(f->way),
                f->way == Way::Row && f->agrees ? " (its own name agrees)" : "", f->copies,
                f->copies == 1 ? "y" : "ies");
        }
    }
    if (known == 0) {
        Log("psys index: NONE of the catalogue's names is a psys in memory (by row or by own name)");
    }
    g_index.store(index, std::memory_order_release);
    if (g_scans == 1) ChaseOwners(*sink, skipLo, skipHi);
    delete sink;
    delete wanted;
    {
        std::lock_guard lock(g_lock);
        g_state.store(State::Done, std::memory_order_release);
    }
    return 0;
}

void Seed() {
    for (int e = 0; e < fxcat::kCount; ++e) {
        const fxcat::Entry* entry = fxcat::At(e);
        for (int k = 0; k < fxcat::kMostNames && entry->names[k]; ++k) g_wanted.Add(fxcat::NameHash(entry->names[k]));
    }
}

}  // namespace

void Want(uint64_t hash) {
    std::lock_guard lock(g_lock);
    if (g_wanted.count == 0) Seed();
    if (!g_wanted.Has(hash) && g_wanted.Add(hash)) g_wantedNew = true;
}

void Request(const char* who) {
    std::lock_guard lock(g_lock);
    if (g_wanted.count == 0) Seed();
    const State s = g_state.load(std::memory_order_acquire);
    if (s == State::Scanning) return;
    if (s == State::Done && !g_wantedNew) return;
    if (g_scans >= kMostScans) return;
    if (!g_imageLo) {
        const HMODULE exe = GetModuleHandleW(nullptr);
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(exe);
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(reinterpret_cast<const uint8_t*>(exe) + dos->e_lfanew);
        g_imageLo = reinterpret_cast<uintptr_t>(exe);
        g_imageHi = g_imageLo + nt->OptionalHeader.SizeOfImage;
    }
    ++g_scans;
    g_state.store(State::Scanning, std::memory_order_release);
    HANDLE t = CreateThread(nullptr, 0, &ScanThread, nullptr, 0, nullptr);
    if (!t) {
        g_state.store(s, std::memory_order_release);
        Log("psys index: the scan thread could not start (asked by %s)", who);
        return;
    }
    CloseHandle(t);
    Log("psys index: scan %d started (asked by %s): the game's memory, read only, on a background thread, "
        "for %d wanted name(s) as table rows and every psys by its own name", g_scans, who, g_wanted.count);
}

State Now() { return g_state.load(std::memory_order_acquire); }

uintptr_t Lookup(uint64_t hash, Entry* how) {
    const Index* index = g_index.load(std::memory_order_acquire);
    const Entry* e = index ? index->Find(hash) : nullptr;
    if (!e) {
        bool wanted;
        {
            std::lock_guard lock(g_lock);
            wanted = g_wanted.Has(hash);
        }
        if (!wanted) Want(hash);
        if (Now() == State::Done) Request("a name not wanted before");
        return 0;
    }
    uintptr_t vt = 0, held = 0;
    int32_t kind = 0;
    const bool ok = ReadValue(e->res, &vt) && vt == e->vtable && ReadValue(e->res + kResKind, &kind) &&
                    kind == kPsysKind &&
                    (e->way != Way::Row || (ReadValue(e->holder, &held) && held == e->res));
    if (!ok) {
        static std::atomic<int> said{0};
        if (said.fetch_add(1) < 8) {
            Log("psys index: %016llX's resource %llX is gone (freed or moved): a rescan asked",
                static_cast<unsigned long long>(hash), static_cast<unsigned long long>(e->res));
        }
        {
            std::lock_guard lock(g_lock);
            g_wantedNew = true;
        }
        Request("a stale resource");
        return 0;
    }
    if (how) *how = *e;
    return e->res;
}

void Describe(const Entry& e, char* out, size_t size) {
    if (e.way == Way::Row) {
        std::snprintf(out, size, "the global scan: a table row at %llX (holder %llX%s)",
                      static_cast<unsigned long long>(e.row), static_cast<unsigned long long>(e.holder),
                      e.agrees ? "; its own name agrees" : "");
    } else {
        std::snprintf(out, size, "the global scan: a psys by its own name (resource %llX)",
                      static_cast<unsigned long long>(e.res));
    }
}

}  // namespace tsv::psysindex
