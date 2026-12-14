#include "game/SpiritFxGame.h"
#include "core/PerfHook.h"  // perf/game-thread

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <new>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "game/ChiHomuraGame.h"
#include "game/Spirit.h"

// The Legends spawn-in's visual, the game's side (SpiritFxGame.h; docs/SPIRIT-RESPAWN.md section 8).
namespace tsv::spirit::fxgame {
namespace {

using fx::Resident;
using fx::Row;
using fx::State;
using fx::Value;

// --- The game's member search [static, build v1053.9.1110.1020] --------------------------------
struct Bytes {
    uintptr_t at;
    uint8_t bytes[20];
    size_t size;
    const char* what;
};
constexpr Bytes kChecks[] = {
    // +0x843B40(class, id, kind): rows [class+0x18], count [class+0x20], 0x18-byte rows.
    {0x843B40, {0x48, 0x8B, 0x41, 0x18, 0x45, 0x0F, 0xB6, 0xD0, 0x48, 0x63, 0x49, 0x20}, 12,
     "the member search +0x843B40 (rows +0x18, count +0x20)"},
    // Its end with kind 0xFF: the row's offset at +8.
    {0x843C66, {0x8B, 0x40, 0x08, 0xC3}, 4, "the member's offset (+0x843C66, row +8)"},
    // +0x8441B0(ctx, id, kind): the class [ctx+0x20], the parent [ctx+0x18], the data [ctx+0x78].
    {0x8441D0, {0x48, 0x8B, 0x4B, 0x20}, 4, "the context's class (+0x8441D0, ctx +0x20)"},
    {0x8441E9, {0x48, 0x8B, 0x5B, 0x18}, 4, "the context's parent (+0x8441E9, ctx +0x18)"},
    {0x844204, {0x48, 0x8B, 0x4B, 0x78}, 4, "the context's data (+0x844204, ctx +0x78)"},
};
// The event post +0x7E0810(component, event, ...): the component's context at +0x20.
constexpr Bytes kPost{0x7E0810,
                      {0x40, 0x57, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x40, 0x48, 0x8B, 0xF9, 0x45,
                       0x8B, 0xF1, 0x48, 0x8B, 0x49, 0x20},
                      20, "the event post +0x7E0810"};
constexpr uintptr_t kComponentCtx = 0x20;

uintptr_t g_base = 0;
std::atomic<bool> g_ready{false};
safetyhook::MidHook g_postHook;

// The hero script's class, once seen; the classes seen not to be it (the hook's and the walk's).
std::atomic<uintptr_t> g_heroClass{0};
std::atomic<uintptr_t> g_postCtx{0};      // the last context the event post had of that class
std::atomic<uint32_t> g_postSeen{0};
constexpr int kNotMost = 1024;
uintptr_t g_not[kNotMost] = {};
int g_notCount = 0;
std::atomic_flag g_notLock = ATOMIC_FLAG_INIT;

// The game's thread.
Resident g_rows[fx::kHeroFxCount];
uintptr_t g_lastJin = 0;

bool Read(uintptr_t at, void* out, size_t size) {
    if (at < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(at), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Same(const Bytes& b) {
    uint8_t got[sizeof(b.bytes)] = {};
    return Read(g_base + b.at, got, b.size) && std::memcmp(got, b.bytes, b.size) == 0;
}

// A class's row of `id`: 1 found (`*row`, `*index`, `*count`), 0 not there, -1 not a believable class.
int ClassHas(uintptr_t cls, uint64_t id, Row* row, int* index, int* count) {
    uintptr_t rows = 0;
    int32_t n = 0;
    if (!Read(cls + fx::kClassRows, &rows, sizeof(rows)) || !Read(cls + fx::kClassCount, &n, sizeof(n))) return -1;
    if (rows < 0x10000 || !fx::CountBelievable(n)) return -1;
    constexpr int kChunk = 64;
    uint8_t buf[kChunk * fx::kRowSize];
    for (int from = 0; from < n; from += kChunk) {
        const int take = n - from < kChunk ? n - from : kChunk;
        if (!Read(rows + from * fx::kRowSize, buf, take * fx::kRowSize)) return -1;
        const int i = fx::FindRow(buf, take, id);
        if (i >= 0) {
            *row = fx::RowAt(buf, i);
            *index = from + i;
            *count = n;
            return 1;
        }
    }
    *count = n;
    return 0;
}

bool KnownNot(uintptr_t cls) {
    for (int i = 0; i < g_notCount; ++i) {
        if (g_not[i] == cls) return true;
    }
    return false;
}

// Whether `ctx` (or one of its parents) is the hero script's: its context `*owner` (whose data holds
// the member) and the spawn-in's row. Any thread; the cache is taken with a try-lock (busy: no).
bool HeroCtx(uintptr_t ctx, uintptr_t* owner, Row* row, int* index, int* count) {
    const uint64_t key = fx::HeroFxKey(fx::kSpawnIn);
    uintptr_t c = ctx;
    for (int depth = 0; depth < fx::kMostParents && c >= 0x10000; ++depth) {
        uintptr_t cls = 0;
        if (!Read(c + fx::kCtxClass, &cls, sizeof(cls)) || cls < 0x10000) return false;
        const uintptr_t hero = g_heroClass.load(std::memory_order_relaxed);
        if (cls == hero || !hero) {
            bool skip = false;
            if (!hero) {
                if (g_notLock.test_and_set(std::memory_order_acquire)) return false;
                skip = KnownNot(cls);
                g_notLock.clear(std::memory_order_release);
            }
            if (!skip) {
                const int has = ClassHas(cls, key, row, index, count);
                if (has == 1) {
                    g_heroClass.store(cls, std::memory_order_relaxed);
                    *owner = c;
                    return true;
                }
                if (has == 0 && !hero && !g_notLock.test_and_set(std::memory_order_acquire)) {
                    if (g_notCount < kNotMost && !KnownNot(cls)) g_not[g_notCount++] = cls;
                    g_notLock.clear(std::memory_order_release);
                }
            }
        }
        if (!Read(c + fx::kCtxParent, &c, sizeof(c))) return false;
    }
    return false;
}

// The event post: a component's context, kept when it is the hero script's.
void OnPost(SafetyHookContext& ctx) {
    uintptr_t sctx = 0;
    if (!Read(ctx.rcx + kComponentCtx, &sctx, sizeof(sctx)) || sctx < 0x10000) return;
    uintptr_t owner = 0;
    Row row;
    int index = 0, count = 0;
    if (HeroCtx(sctx, &owner, &row, &index, &count)) {
        g_postCtx.store(owner, std::memory_order_relaxed);
        g_postSeen.fetch_add(1, std::memory_order_relaxed);
    }
}

// The walk from Jin's object: its pointers as contexts and as components (one level, then one more
// through each pointed object's first words). The game's thread, at a spawn only.
constexpr uintptr_t kJinSpan = 0x3000;
constexpr uintptr_t kInnerSpan = 0x200;

uintptr_t WalkFromJin(uintptr_t jin, int* looked) {
    static uintptr_t outer[kJinSpan / 8];
    static uintptr_t inner[kInnerSpan / 8];
    *looked = 0;
    if (!Read(jin, outer, sizeof(outer))) return 0;
    uintptr_t owner = 0;
    Row row;
    int index = 0, count = 0;
    const auto tryOne = [&](uintptr_t p) -> bool {
        if (!fx::LooksLikePointer(p)) return false;
        ++*looked;
        uintptr_t asCtx = 0;
        if (HeroCtx(p, &owner, &row, &index, &count)) return true;
        return Read(p + kComponentCtx, &asCtx, sizeof(asCtx)) && fx::LooksLikePointer(asCtx) &&
               HeroCtx(asCtx, &owner, &row, &index, &count);
    };
    for (uintptr_t p : outer) {
        if (tryOne(p)) return owner;
    }
    for (uintptr_t p : outer) {
        if (!fx::LooksLikePointer(p) || !Read(p, inner, sizeof(inner))) continue;
        for (uintptr_t q : inner) {
            if (tryOne(q)) return owner;
        }
    }
    return 0;
}

// Every effect member of the table read from the hero context `owner` (logged).
void ReadMembers(uintptr_t jin, uintptr_t owner, const char* how) {
    uintptr_t cls = 0, data = 0;
    Read(owner + fx::kCtxClass, &cls, sizeof(cls));
    Read(owner + fx::kCtxData, &data, sizeof(data));
    for (int i = 0; i < fx::kHeroFxCount; ++i) {
        Resident& r = g_rows[i];
        ++r.tries;
        Row row;
        int index = 0, count = 0;
        const int has = ClassHas(cls, fx::HeroFxKey(i), &row, &index, &count);
        if (has != 1 || data < 0x10000) {
            r.state = State::Missing;
            Log("%s: legends fx: `%s` NOT a member of the hero script's class %llX (%d rows; its data %llX)",
                kName, fx::kHeroFx[i].name, static_cast<unsigned long long>(cls), count,
                static_cast<unsigned long long>(data));
            continue;
        }
        r.ctx = owner;
        r.at = data + static_cast<intptr_t>(row.offset);
        uint64_t word[2] = {};
        int32_t kind = 0;
        const bool read = Read(r.at, word, sizeof(word));
        const bool kindRead = read && fx::LooksLikePointer(word[0]) && Read(word[0] + 0x10, &kind, sizeof(kind));
        r.value = read ? fx::Classify(word[0], kindRead, kind) : Value::Unread;
        r.kind = kindRead ? kind : 0;
        r.state = State::Found;
        uintptr_t vt = 0;
        if (kindRead) Read(word[0], &vt, sizeof(vt));
        Log("%s: legends fx: `%s` (%s) found by %s on Jin %llX: context %llX, class %llX, row %d of %d (flags "
            "%08X: %s, offset 0x%X), at %llX: %016llX %016llX = %s",
            kName, fx::kHeroFx[i].name, fx::kHeroFx[i].what, how, static_cast<unsigned long long>(jin),
            static_cast<unsigned long long>(owner), static_cast<unsigned long long>(cls), index, count,
            static_cast<uint32_t>(row.flags), fx::KindName(fx::KindOfFlags(row.flags)), row.offset,
            static_cast<unsigned long long>(r.at), static_cast<unsigned long long>(word[0]),
            static_cast<unsigned long long>(word[1]), fx::ValueName(r.value));
        if (kindRead) {
            Log("%s: legends fx: `%s`'s object: kind 0x%X, vtable %llX (exe+0x%llX)", kName, fx::kHeroFx[i].name,
                kind, static_cast<unsigned long long>(vt),
                static_cast<unsigned long long>(vt > g_base ? vt - g_base : 0));
        }
    }
}

// --- Stage 2: the memory scan (SpiritFx.h; docs/SPIRIT-RESPAWN.md section 9) -------------------
// Read only: VirtualQuery, every region read in place under SEH; its own memory (one VirtualAlloc
// block) and its thread's stack left out, so it never finds its own notes. Below normal priority.
constexpr size_t kScanChunk = 4u << 20;
constexpr uint64_t kScanMostBytes = 96ull << 30;
constexpr DWORD kScanMostPassMs = 90000;
constexpr int kMostScans = 3;
constexpr int kMostSpawnRows = 8;  // fxp_spawn's member-row hits taken to pass 2

enum : int { kScanIdle = 0, kScanRunning = 1, kScanDone = 2 };
std::atomic<int> g_scanState{kScanIdle};
std::atomic<int> g_scanCount{0};
std::atomic<bool> g_scanStop{false};
std::atomic<const fx::ScanFound*> g_scanFound{nullptr};  // the last scan's (never freed: readers)
uintptr_t g_imageLo = 0, g_imageHi = 0;

// What a pass needs (in the scan's own block, never on the stack).
struct ScanWork {
    fx::ScanFound found;
    int pass = 1;
    uintptr_t rows[kMostSpawnRows] = {};  // pass 2: fxp_spawn's member-row hits
    int rowCount = 0;
    uintptr_t rowLo = 0, rowHi = 0;       // pass 2's range of rows pointers
    uintptr_t skipLo = 0, skipHi = 0;     // the block
    uintptr_t stackLo = 0, stackHi = 0;   // the thread's stack
    bool mapped = false;                  // the region being read
};

bool ScanRead(uintptr_t at, void* out, size_t size) {
    if (at < 0x10000 || at > 0x7FFFFFFFFFFFull) return false;
    MEMORY_BASIC_INFORMATION m;
    if (VirtualQuery(reinterpret_cast<const void*>(at), &m, sizeof(m)) != sizeof(m)) return false;
    const uintptr_t end = reinterpret_cast<uintptr_t>(m.BaseAddress) + m.RegionSize;
    if (at + size > end || m.State != MEM_COMMIT ||
        (m.Protect & (PAGE_GUARD | PAGE_NOACCESS | PAGE_NOCACHE | PAGE_WRITECOMBINE)) ||
        !(m.Protect & (PAGE_READWRITE | PAGE_READONLY | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE |
                       PAGE_EXECUTE_READ | PAGE_EXECUTE_WRITECOPY))) {
        return false;
    }
    return Read(at, out, size);
}

void ScanWords(const uint64_t* q, size_t n, uintptr_t at, ScanWork* w) {
    for (size_t k = 0; k < n; ++k) {
        const uint64_t v = q[k];
        const uintptr_t here = at + k * 8;
        if (w->pass == 1) {
            const int idx = fx::HeroFxHashIndex(v);
            if (idx < 0) continue;
            fx::ScanHit h;
            h.at = here;
            h.hash = idx;
            if (k + 1 < n) h.next = q[k + 1];
            else ScanRead(here + 8, &h.next, sizeof(h.next));
            h.shape = fx::ShapeOf(h.next);
            h.mapped = w->mapped;
            w->found.Hit(h);
            if (idx == 0 && h.shape == fx::Shape::MemberRow && w->rowCount < kMostSpawnRows) {
                w->rows[w->rowCount++] = here;
            }
        } else if (w->pass == 2) {
            if (v < w->rowLo || v > w->rowHi) continue;
            for (int r = 0; r < w->rowCount; ++r) {
                const int i = fx::RowIndexOf(v, w->rows[r]);
                if (i < 0) continue;
                int32_t count = 0;
                if (!ScanRead(here + (fx::kClassCount - fx::kClassRows), &count, sizeof(count))) continue;
                if (!fx::ClassCountFits(count, i)) continue;
                fx::ScanClass c;
                c.cls = here - fx::kClassRows;
                c.row = i;
                c.count = count;
                w->found.AddClass(c);
            }
        } else {
            for (int c = 0; c < w->found.classCount; ++c) {
                if (v != w->found.classes[c].cls) continue;
                const uintptr_t ctx = here - fx::kCtxClass;
                uintptr_t data = 0;
                if (ScanRead(ctx + fx::kCtxData, &data, sizeof(data)) && fx::LooksLikePointer(data)) {
                    w->found.AddContext(ctx);
                }
            }
        }
    }
}

bool ScanChunk(const uint64_t* q, size_t n, uintptr_t at, ScanWork* w) {
    __try {
        ScanWords(q, n, at, w);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ScanRegion(const MEMORY_BASIC_INFORMATION& m) {
    if (m.State != MEM_COMMIT || m.Type == MEM_IMAGE) return false;
    const DWORD p = m.Protect;
    if (p & (PAGE_GUARD | PAGE_NOCACHE | PAGE_WRITECOMBINE | PAGE_NOACCESS)) return false;
    return (p & (PAGE_READWRITE | PAGE_READONLY | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE)) != 0;
}

struct ScanStats {
    uint64_t bytes = 0;
    int regions = 0;
    int faults = 0;
    DWORD ms = 0;
    bool cut = false;
};

ScanStats ScanPass(ScanWork* w) {
    ScanStats st;
    const DWORD start = GetTickCount();
    uintptr_t at = 0x10000;
    MEMORY_BASIC_INFORMATION m;
    while (at < 0x7FFFFFFF0000ull && VirtualQuery(reinterpret_cast<void*>(at), &m, sizeof(m)) == sizeof(m)) {
        if (g_scanStop.load(std::memory_order_relaxed)) {
            st.cut = true;
            break;
        }
        const uintptr_t lo = reinterpret_cast<uintptr_t>(m.BaseAddress);
        const uintptr_t hi = lo + m.RegionSize;
        if (hi <= at) break;
        at = hi;
        if (!ScanRegion(m) || (lo < w->skipHi && hi > w->skipLo) || (lo < w->stackHi && hi > w->stackLo)) continue;
        ++st.regions;
        w->mapped = m.Type == MEM_MAPPED;
        for (uintptr_t c = lo; c < hi; c += kScanChunk) {
            const uintptr_t to = (hi - c > kScanChunk) ? c + kScanChunk : hi;
            if (!ScanChunk(reinterpret_cast<const uint64_t*>(c), (to - c) / 8, c, w)) ++st.faults;
            st.bytes += to - c;
        }
        st.ms = GetTickCount() - start;
        if (st.bytes > kScanMostBytes || st.ms > kScanMostPassMs) {
            st.cut = true;
            break;
        }
    }
    st.ms = GetTickCount() - start;
    return st;
}

// A {fxp_spawn, pointer} row: the pointer a psys (the address of that word), or a holder whose first
// word is one (the holder): the address PlaySpawnIn reads the resource from. 0 when neither.
uintptr_t NamedPsysAt(const fx::ScanHit& h, int32_t* kind) {
    *kind = 0;
    uintptr_t vt = 0;
    int32_t k = 0;
    if (ScanRead(h.next + 0x10, &k, sizeof(k)) && ScanRead(h.next, &vt, sizeof(vt))) {
        *kind = k;
        if (k == fx::kPsysKind && vt >= g_imageLo && vt < g_imageHi) return static_cast<uintptr_t>(h.at + 8);
    }
    uintptr_t res = 0;
    if (ScanRead(h.next, &res, sizeof(res)) && fx::LooksLikePointer(res) && ScanRead(res + 0x10, &k, sizeof(k)) &&
        ScanRead(res, &vt, sizeof(vt))) {
        if (!*kind || k == fx::kPsysKind || k == fx::kNodeKind) *kind = k;
        if (k == fx::kPsysKind && vt >= g_imageLo && vt < g_imageHi) return static_cast<uintptr_t>(h.next);
    }
    return 0;
}

DWORD WINAPI ScanThread(void* param) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    const int scan = static_cast<int>(reinterpret_cast<uintptr_t>(param));
    auto* w = static_cast<ScanWork*>(VirtualAlloc(nullptr, sizeof(ScanWork), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!w) {
        Log("%s: legends fx: scan %d: no memory for its notes: not run", kName, scan);
        g_scanState.store(kScanDone, std::memory_order_release);
        return 0;
    }
    new (w) ScanWork();
    w->skipLo = reinterpret_cast<uintptr_t>(w);
    w->skipHi = w->skipLo + sizeof(ScanWork);
    ULONG_PTR sLo = 0, sHi = 0;
    GetCurrentThreadStackLimits(&sLo, &sHi);
    w->stackLo = sLo;
    w->stackHi = sHi;
    fx::ScanFound& f = w->found;

    w->pass = 1;
    const ScanStats s1 = ScanPass(w);
    Log("%s: legends fx: scan %d pass 1 (the hero's 12 `fxp_` hashes): %llu MB in %d region(s), %lu ms%s, %d "
        "fault(s); %d hit(s): %d class member row(s), %d in the package's own table, %d {name, pointer} row(s), "
        "%d other; `fxp_spawn`: %d member row(s), %d package table, %d named row(s), %d other",
        kName, scan, static_cast<unsigned long long>(s1.bytes >> 20), s1.regions, static_cast<unsigned long>(s1.ms),
        s1.cut ? " (CUT by its bound)" : "", s1.faults, f.hitsSeen, f.shapes[0], f.shapes[1], f.shapes[2], f.shapes[3],
        f.spawnShapes[0], f.spawnShapes[1], f.spawnShapes[2], f.spawnShapes[3]);
    for (int i = 0; i < f.hitCount; ++i) {
        const fx::ScanHit& h = f.hits[i];
        Log("%s: legends fx: scan %d hit %d: %016llX (%s) at %llX (%s): next %016llX = %s", kName, scan, i,
            static_cast<unsigned long long>(fx::kHeroFxHashes[h.hash]), fx::HeroFxHashName(h.hash),
            static_cast<unsigned long long>(h.at), h.mapped ? "a mapped view" : "private memory",
            static_cast<unsigned long long>(h.next), fx::ShapeName(h.shape));
    }
    // The {fxp_spawn, pointer} rows: a psys there is playable at once.
    for (int i = 0; i < f.hitCount; ++i) {
        const fx::ScanHit& h = f.hits[i];
        if (h.hash != 0) continue;
        if (h.shape != fx::Shape::NamedRow && !(h.shape == fx::Shape::MemberRow && fx::LooksLikePointer(h.next))) continue;
        int32_t kind = 0;
        const uintptr_t at = NamedPsysAt(h, &kind);
        Log("%s: legends fx: scan %d: the row {fxp_spawn, %llX} at %llX: %s (kind 0x%X)", kName, scan,
            static_cast<unsigned long long>(h.next), static_cast<unsigned long long>(h.at),
            at ? "a PSYS (playable)" : kind == fx::kNodeKind ? "a scene node (a prefab; not started)" : "not a psys",
            static_cast<unsigned>(kind));
        if (at && !f.named) {
            f.named = at;
            f.namedKind = kind;
        } else if (!f.namedKind) {
            f.namedKind = kind;
        }
    }
    // Pass 2: the classes whose rows hold an fxp_spawn member row.
    if (w->rowCount > 0) {
        w->rowLo = w->rows[0];
        w->rowHi = w->rows[0];
        for (int r = 0; r < w->rowCount; ++r) {
            if (w->rows[r] < w->rowLo) w->rowLo = w->rows[r];
            if (w->rows[r] > w->rowHi) w->rowHi = w->rows[r];
        }
        const uintptr_t back = static_cast<uintptr_t>(fx::kMostRowsBack) * fx::kRowSize;
        w->rowLo = w->rowLo > back ? w->rowLo - back : 0;
        w->pass = 2;
        const ScanStats s2 = ScanPass(w);
        Log("%s: legends fx: scan %d pass 2 (the class of %d `fxp_spawn` member row(s)): %lu ms%s; %d class(es)", kName,
            scan, w->rowCount, static_cast<unsigned long>(s2.ms), s2.cut ? " (CUT)" : "", f.classCount);
        for (int c = 0; c < f.classCount; ++c) {
            Log("%s: legends fx: scan %d: class %llX: %d member rows, `fxp_spawn` is row %d", kName, scan,
                static_cast<unsigned long long>(f.classes[c].cls), f.classes[c].count, f.classes[c].row);
        }
    }
    // Pass 3: the contexts of those classes.
    if (f.classCount > 0) {
        w->pass = 3;
        const ScanStats s3 = ScanPass(w);
        Log("%s: legends fx: scan %d pass 3 (the contexts of %d class(es)): %lu ms%s; %d context(s)", kName, scan,
            f.classCount, static_cast<unsigned long>(s3.ms), s3.cut ? " (CUT)" : "", f.contextCount);
        for (int c = 0; c < f.contextCount; ++c) {
            uintptr_t data = 0, parent = 0;
            ScanRead(f.contexts[c] + fx::kCtxData, &data, sizeof(data));
            ScanRead(f.contexts[c] + fx::kCtxParent, &parent, sizeof(parent));
            Log("%s: legends fx: scan %d: context %llX (data %llX, parent %llX)", kName, scan,
                static_cast<unsigned long long>(f.contexts[c]), static_cast<unsigned long long>(data),
                static_cast<unsigned long long>(parent));
        }
    }
    Log("%s: legends fx: scan %d says: %s", kName, scan, fx::ScanCaseName(fx::CaseOf(f)));
    g_scanFound.store(&w->found, std::memory_order_release);
    g_scanState.store(kScanDone, std::memory_order_release);
    return 0;
}

// Starts a scan unless one runs, or the session's are used up. `again`: a rescan (the last one's
// finds went stale).
void RequestScan(const char* who, bool again) {
    int expect = again ? kScanDone : kScanIdle;
    if (!g_scanState.compare_exchange_strong(expect, kScanRunning, std::memory_order_acq_rel)) return;
    const int n = g_scanCount.fetch_add(1, std::memory_order_relaxed) + 1;
    if (n > kMostScans) {
        g_scanState.store(kScanDone, std::memory_order_release);
        return;
    }
    if (!g_imageLo) {
        const HMODULE exe = GetModuleHandleW(nullptr);
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(exe);
        const auto* nt =
            reinterpret_cast<const IMAGE_NT_HEADERS64*>(reinterpret_cast<const uint8_t*>(exe) + dos->e_lfanew);
        g_imageLo = reinterpret_cast<uintptr_t>(exe);
        g_imageHi = g_imageLo + nt->OptionalHeader.SizeOfImage;
    }
    HANDLE t = CreateThread(nullptr, 0, &ScanThread, reinterpret_cast<void*>(static_cast<uintptr_t>(n)), 0, nullptr);
    if (!t) {
        g_scanState.store(again ? kScanDone : kScanIdle, std::memory_order_release);
        Log("%s: legends fx: the memory scan's thread could not start (asked by %s)", kName, who);
        return;
    }
    CloseHandle(t);
    Log("%s: legends fx: memory scan %d of at most %d started (asked by %s): the game's memory, read only, on a "
        "background thread, for the hero's 12 `fxp_` hashes, then their class and its contexts",
        kName, n, kMostScans, who);
}

const char* ScanStateText() {
    switch (g_scanState.load(std::memory_order_acquire)) {
        case kScanIdle: return "not run yet";
        case kScanRunning: return "running";
        default: {
            const fx::ScanFound* f = g_scanFound.load(std::memory_order_acquire);
            if (!f) return "done, nothing kept";
            switch (fx::CaseOf(*f)) {
                case fx::ScanCase::Playable: return "done: case A' (a {fxp_spawn, psys} row)";
                case fx::ScanCase::Context: return "done: case A (contexts found)";
                case fx::ScanCase::ClassOnly: return "done: case B (the class, no context)";
                case fx::ScanCase::FileOnly: return "done: case C (only data, no class)";
                case fx::ScanCase::Nowhere: return "done: case C' (nowhere)";
            }
            return "done";
        }
    }
}

// The scan's finds used when the walk and the event post found nothing: a context of the hero class
// (checked again), else a {fxp_spawn, psys} row (checked again). True when the row is now Found.
bool FromScan(uintptr_t jin) {
    const fx::ScanFound* f = g_scanFound.load(std::memory_order_acquire);
    if (!f) return false;
    for (int c = 0; c < f->contextCount; ++c) {
        uintptr_t owner = 0;
        Row row;
        int index = 0, count = 0;
        if (HeroCtx(static_cast<uintptr_t>(f->contexts[c]), &owner, &row, &index, &count)) {
            ReadMembers(jin, owner, "the memory scan (a context of the hero class, not reachable from Jin)");
            if (g_rows[fx::kSpawnIn].state == State::Found) return true;
        }
    }
    if (f->named) {
        uint64_t word = 0;
        int32_t kind = 0;
        if (Read(static_cast<uintptr_t>(f->named), &word, sizeof(word)) && fx::LooksLikePointer(word) &&
            Read(static_cast<uintptr_t>(word) + 0x10, &kind, sizeof(kind)) && kind == fx::kPsysKind) {
            Resident& r = g_rows[fx::kSpawnIn];
            r.state = State::Found;
            r.at = f->named;
            r.value = Value::Psys;
            r.kind = kind;
            Log("%s: legends fx: `fxp_spawn` found by the memory scan: a {fxp_spawn, psys} row; the psys %llX "
                "(read at %llX)",
                kName, static_cast<unsigned long long>(word), static_cast<unsigned long long>(f->named));
            return true;
        }
    }
    // What it found has gone (a load made it again): scanned again, once more at most per Jin.
    if (f->contextCount > 0 || f->named) RequestScan("its finds went stale", true);
    return false;
}

void Look(uintptr_t jin) {
    int looked = 0;
    uintptr_t owner = WalkFromJin(jin, &looked);
    const char* how = "the walk from Jin's object";
    if (!owner) {
        // The event post's: checked again (its class is the hero's) before it is believed.
        const uintptr_t seen = g_postCtx.load(std::memory_order_relaxed);
        uintptr_t again = 0;
        Row row;
        int index = 0, count = 0;
        if (seen && HeroCtx(seen, &again, &row, &index, &count)) {
            owner = again;
            how = "the game's event post (+0x7E0810)";
        }
    }
    if (!owner && FromScan(jin)) return;
    if (!owner) {
        RequestScan("the hero's context not found near Jin", false);
        for (Resident& r : g_rows) {
            ++r.tries;
            r.state = State::Missing;
        }
        const bool knew = g_heroClass.load(std::memory_order_relaxed) != 0;
        Log("%s: legends fx: the hero script's context NOT found on Jin %llX (try %d of %d; %d pointer(s) "
            "looked at; the hero class %s; the event post %s, %u hero context(s) seen there; the memory scan %s)",
            kName, static_cast<unsigned long long>(jin), g_rows[fx::kSpawnIn].tries, fx::kMostTriesPerJin, looked,
            knew ? "known (forgotten now: a load may have made it again)" : "never seen",
            g_postHook ? "hooked" : "not hooked", g_postSeen.load(std::memory_order_relaxed), ScanStateText());
        // A class seen in an older world may be gone: looked for afresh at the next try.
        if (knew && !g_notLock.test_and_set(std::memory_order_acquire)) {
            g_heroClass.store(0, std::memory_order_relaxed);
            g_postCtx.store(0, std::memory_order_relaxed);
            g_notCount = 0;
            g_notLock.clear(std::memory_order_release);
        }
        return;
    }
    ReadMembers(jin, owner, how);
}

}  // namespace

void Install(uintptr_t base) {
    g_base = base;
    bool all = true;
    for (const Bytes& b : kChecks) {
        const bool same = Same(b);
        all = all && same;
        if (!same) Log("%s: legends fx: %s NOT found (other bytes)", kName, b.what);
    }
    g_ready.store(all, std::memory_order_relaxed);
    if (all && Same(kPost)) {
        g_postHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kPost.at), TSV_PERF_MID(OnPost, "SpiritFxGame: OnPost"));
    }
    Log("%s: legends fx: the game's member search %s; the event post +0x7E0810 %s", kName,
        all ? "found (the hero's `fxp_spawn` is looked for at each spawn)"
            : "NOT found: no Legends spawn-in effect, the smoke bomb instead",
        g_postHook ? "hooked (it shows the hero script's context)" : "not hooked (the walk from Jin only)");
}

void Remove() {
    g_scanStop.store(true, std::memory_order_relaxed);
    g_postHook = {};
    g_ready.store(false, std::memory_order_relaxed);
}

void Prepare(const char* who) {
    if (g_ready.load(std::memory_order_relaxed)) RequestScan(who, false);
}

namespace {
// The spawn-in looked for on `jin` (the walk, the event post, the scan's finds): 1 the row is Found
// (`*v`, `*word` its value now), 0 not (why in `why`), -1 the game's code not found.
int Resolve(uintptr_t jin, Value* v, uint64_t* word, char* why, size_t whySize) {
    if (why && whySize) why[0] = 0;
    if (!g_ready.load(std::memory_order_relaxed)) {
        if (why) std::snprintf(why, whySize, "the game's member search not found (another build?)");
        return -1;
    }
    if (!jin) {
        if (why) std::snprintf(why, whySize, "no Jin");
        return 0;
    }
    if (jin != g_lastJin) {
        fx::NewJin(g_rows, fx::kHeroFxCount, jin);
        g_lastJin = jin;
    }
    if (fx::ShouldLook(g_rows[fx::kSpawnIn], jin)) Look(jin);
    const Resident& r = g_rows[fx::kSpawnIn];
    if (r.state != State::Found) {
        if (why) {
            std::snprintf(why, whySize, "the hero's `fxp_spawn` %s (try %d; the memory scan %s)",
                          fx::StateName(r.state), r.tries, ScanStateText());
        }
        return 0;
    }
    int32_t kind = 0;
    *word = 0;
    const bool read = Read(r.at, word, sizeof(*word));
    const bool kindRead = read && fx::LooksLikePointer(*word) && Read(*word + 0x10, &kind, sizeof(kind));
    *v = read ? fx::Classify(*word, kindRead, kind) : Value::Unread;
    return 1;
}
}  // namespace

int FindSpawnIn(uintptr_t jin, char* why, size_t whySize) {
    Value v = Value::Unread;
    uint64_t word = 0;
    const int found = Resolve(jin, &v, &word, why, whySize);
    if (found != 1) return found;
    if (why) {
        std::snprintf(why, whySize, "the hero's `fxp_spawn` found, holding %016llX: %s%s",
                      static_cast<unsigned long long>(word), fx::ValueName(v),
                      v == Value::Psys ? " (legends would START it)"
                      : v == Value::Hash ? " (legends would look it up by name)"
                                         : " (legends would make the smoke bomb)");
    }
    return v == Value::Psys || v == Value::Hash ? 1 : 0;
}

int PlaySpawnIn(uintptr_t jin, uintptr_t* object, bool* kept, char* why, size_t whySize) {
    *object = 0;
    *kept = false;
    Value v = Value::Unread;
    uint64_t word = 0;
    const int found = Resolve(jin, &v, &word, why, whySize);
    if (found != 1) return found;
    if (v == Value::Psys) {
        const int got = chihomura::PsysPlayResource(jin, static_cast<uintptr_t>(word), object, kept);
        if (why) {
            std::snprintf(why, whySize, "the hero's `fxp_spawn` psys %llX: %s", static_cast<unsigned long long>(word),
                          got == 1 ? "STARTED" : got == -1 ? "the psys code not found" : "the game's call failed");
        }
        return got == 1 ? 1 : got == -1 ? -1 : 0;
    }
    if (v == Value::Hash) {
        // A name: looked up as Chi-Homura looks a psys up by its name hash.
        char where[160] = "";
        const int got = chihomura::PsysPlayOnce(jin, jin, word, object, kept, where, sizeof(where));
        if (why) {
            std::snprintf(why, whySize, "the hero's `fxp_spawn` holds %016llX (a name?): %s (%s)",
                          static_cast<unsigned long long>(word), got == 1 ? "STARTED" : "not started", where);
        }
        return got == 1 ? 1 : 0;
    }
    if (why) {
        std::snprintf(why, whySize, "the hero's `fxp_spawn` holds %016llX: %s", static_cast<unsigned long long>(word),
                      fx::ValueName(v));
    }
    return 0;
}

}  // namespace tsv::spirit::fxgame
