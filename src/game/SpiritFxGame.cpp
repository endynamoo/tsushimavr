#include "game/SpiritFxGame.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>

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
    if (!owner) {
        for (Resident& r : g_rows) {
            ++r.tries;
            r.state = State::Missing;
        }
        const bool knew = g_heroClass.load(std::memory_order_relaxed) != 0;
        Log("%s: legends fx: the hero script's context NOT found on Jin %llX (try %d of %d; %d pointer(s) "
            "looked at; the hero class %s; the event post %s, %u hero context(s) seen there)",
            kName, static_cast<unsigned long long>(jin), g_rows[fx::kSpawnIn].tries, fx::kMostTriesPerJin, looked,
            knew ? "known (forgotten now: a load may have made it again)" : "never seen",
            g_postHook ? "hooked" : "not hooked", g_postSeen.load(std::memory_order_relaxed));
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
        g_postHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kPost.at), &OnPost);
    }
    Log("%s: legends fx: the game's member search %s; the event post +0x7E0810 %s", kName,
        all ? "found (the hero's `fxp_spawn` is looked for at each spawn)"
            : "NOT found: no Legends spawn-in effect, the smoke bomb instead",
        g_postHook ? "hooked (it shows the hero script's context)" : "not hooked (the walk from Jin only)");
}

void Remove() {
    g_postHook = {};
    g_ready.store(false, std::memory_order_relaxed);
}

int PlaySpawnIn(uintptr_t jin, uintptr_t* object, bool* kept, char* why, size_t whySize) {
    *object = 0;
    *kept = false;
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
        if (why) std::snprintf(why, whySize, "the hero's `fxp_spawn` %s (try %d)", fx::StateName(r.state), r.tries);
        return 0;
    }
    uint64_t word = 0;
    int32_t kind = 0;
    const bool read = Read(r.at, &word, sizeof(word));
    const bool kindRead = read && fx::LooksLikePointer(word) && Read(word + 0x10, &kind, sizeof(kind));
    const Value v = read ? fx::Classify(word, kindRead, kind) : Value::Unread;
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
