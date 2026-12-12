// Native stereo's own buffers and banked values in the game (StereoBuffers.h for what the exe
// says and the pure helpers; docs/NATIVE-STEREO.md B12-A). Everything runs on the game's thread:
// the scheduler's begin (inside frame begin, called by the tick and by the second render) and the
// frame end's hook. Off by default: each fix is its own word in native_stereo.txt.

#include "game/StereoBuffersGame.h"

#include <windows.h>

#include <atomic>
#include <cstring>
#include <mutex>

#include <safetyhook.hpp>

#include "common/Log.h"

namespace tsv::stereobuf {
namespace {

uintptr_t g_base = 0;
Places g_places;
safetyhook::MidHook g_resetHook;
bool g_hooked = false;

std::mutex g_wordsLock;
Words g_words;
bool g_wordsSeen = false;
std::atomic<bool> g_ownStreams{false};
std::atomic<bool> g_ownLight{false};
std::atomic<uint8_t> g_viewBank{0};

bool g_right = false;  // between BeforeSecond and AfterSecond (game thread)

// The right render's streams: 2 parities x 12, each as the init makes one (StereoBuffers.h).
// Never freed: the engine never frees a stream (nothing but the init writes the slots), and the
// buffers the engine hangs on them stay its own.
alignas(16) uint8_t g_streams[2][kStreams][kStreamSize];
bool g_streamsMade[2] = {};
SlotSwap g_streamSwap[2];

// The right render's two shadow/light buffer objects (constructor + allocator with the game's
// arguments), swapped in by content.
alignas(16) uint8_t g_light[2][kBufferObject];
bool g_lightMade[2] = {};
bool g_lightFailed = false;
ObjectSwap g_lightSwap[2];

// The view values banked at the left render's scheduler begin.
uint8_t g_viewBanked[kViewWindows][kViewWindow];
bool g_viewValid = false;

struct Stats {
    uint64_t rights = 0;              // second renders seen at their scheduler begin
    uint64_t streamsIn = 0, streamsRefused = 0, streamsBack = 0, streamSlotsKept = 0;
    uint64_t streamsLate = 0;         // put back at the left's begin (the frame end missed it)
    uint64_t lightIn = 0, lightRefused = 0, lightBack = 0, lightRemade = 0;
    uint64_t compared = 0, unread = 0, restoredWords = 0;
    uint64_t changedTicks[kViewWindows] = {};
    int first[kViewWindows] = {-1, -1, -1, -1, -1};
    int worstChanged[kViewWindows] = {};
    uint64_t pointerWords[kViewWindows] = {};
};
Stats g_st;
uint64_t g_lastLog = 0;
int g_lastParity = -1;

constexpr uint64_t kLogEveryMs = 10000;

// --- Memory, guarded ------------------------------------------------------------------------------

bool CopyGuarded(void* to, const void* from, size_t size) {
    __try {
        std::memcpy(to, from, size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Read(uintptr_t at, void* out, size_t size) {
    return CopyGuarded(out, reinterpret_cast<const void*>(at), size);
}

bool Write(uintptr_t at, const void* in, size_t size) {
    return CopyGuarded(reinterpret_cast<void*>(at), in, size);
}

using BufferCtor = void*(__fastcall*)(void*);
using BufferAlloc = void(__fastcall*)(void*, int, int, int, int, int);

// The game's own constructor and allocator on one of ours (the manager's init does the same on
// its two, +0x653AE1). False on a fault or when no resource came back.
bool MakeBuffer(uint8_t* object) {
    __try {
        reinterpret_cast<BufferCtor>(g_base + kBufferCtor)(object);
        reinterpret_cast<BufferAlloc>(g_base + kBufferAlloc)(object, kLightStride, kLightCount,
                                                              kLightR9, kLightFlags, kLightTag);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return ReadU64(object) != 0;
}

int32_t Counter() {
    int32_t c = -1;
    Read(g_base + kFrameCounter, &c, sizeof(c));
    return c;
}

uintptr_t SlotsAt(int parity) {
    return g_base + kAaObject + static_cast<uintptr_t>(SlotOffset(parity, 0));
}

uintptr_t LightAt(int parity) {
    return g_base + kLightBuffersAt + static_cast<uintptr_t>(parity) * kBufferObject;
}

// --- The streams ------------------------------------------------------------------------------------

// The right render's 12 streams of a parity, made once from the game's (their stride and room).
bool MakeStreams(int parity, const uint64_t (&slots)[kStreams]) {
    if (g_streamsMade[parity]) return true;
    for (int i = 0; i < kStreams; ++i) {
        uint8_t game[kStreamSize];
        if (!slots[i] || !Read(static_cast<uintptr_t>(slots[i]), game, sizeof(game)) ||
            !LooksLikeStream(game) ||
            !FreshStream(ReadI32(game + 0x30), ReadI32(game + 0x34), g_streams[parity][i])) {
            return false;
        }
    }
    g_streamsMade[parity] = true;
    return true;
}

// Ours still stand for the game's: the same stride (the game's init could run again).
bool StreamsMatch(int parity, const uint64_t (&slots)[kStreams]) {
    for (int i = 0; i < kStreams; ++i) {
        int32_t stride = 0;
        if (!Read(static_cast<uintptr_t>(slots[i]) + 0x30, &stride, 4) ||
            stride != ReadI32(g_streams[parity][i] + 0x30)) {
            return false;
        }
    }
    return true;
}

void InstallStreams(int parity) {
    uint64_t slots[kStreams], ours[kStreams];
    if (!Read(SlotsAt(parity), slots, sizeof(slots))) {
        ++g_st.streamsRefused;
        return;
    }
    if (!MakeStreams(parity, slots) || !StreamsMatch(parity, slots)) {
        ++g_st.streamsRefused;
        return;
    }
    for (int i = 0; i < kStreams; ++i) ours[i] = reinterpret_cast<uintptr_t>(g_streams[parity][i]);
    const Swap s = Install(slots, ours, &g_streamSwap[parity]);
    if (s != Swap::Done) {
        if (s == Swap::Refused) ++g_st.streamsRefused;
        return;
    }
    if (!Write(SlotsAt(parity), slots, sizeof(slots))) {
        g_streamSwap[parity].installed = false;
        ++g_st.streamsRefused;
        return;
    }
    ++g_st.streamsIn;
}

void RestoreStreams(int parity) {
    if (!g_streamSwap[parity].installed) return;
    uint64_t slots[kStreams], ours[kStreams];
    for (int i = 0; i < kStreams; ++i) ours[i] = reinterpret_cast<uintptr_t>(g_streams[parity][i]);
    if (!Read(SlotsAt(parity), slots, sizeof(slots))) return;  // tried again next time
    const int back = Restore(slots, ours, &g_streamSwap[parity]);
    Write(SlotsAt(parity), slots, sizeof(slots));
    ++g_st.streamsBack;
    g_st.streamSlotsKept += static_cast<uint64_t>(kStreams - back);
}

// --- The shadow/light buffers ------------------------------------------------------------------

void InstallLight(int parity) {
    if (!g_lightMade[parity]) {
        if (g_lightFailed) return;
        if (!MakeBuffer(g_light[parity])) {
            g_lightFailed = true;
            Log("sync stereo: B12-A own_light: the right eye's light buffer %d could NOT be made "
                "(the game's allocator faulted or gave nothing): own_light does nothing this run",
                parity);
            return;
        }
        g_lightMade[parity] = true;
        Log("sync stereo: B12-A own_light: the right eye's light buffer %d made (256 x 64 bytes)",
            parity);
    }
    uint8_t slot[kBufferObject];
    if (!Read(LightAt(parity), slot, sizeof(slot))) {
        ++g_st.lightRefused;
        return;
    }
    const Swap s = InstallObject(slot, g_light[parity], &g_lightSwap[parity]);
    if (s != Swap::Done) {
        if (s == Swap::Refused) ++g_st.lightRefused;
        return;
    }
    if (!Write(LightAt(parity), slot, sizeof(slot))) {
        g_lightSwap[parity].installed = false;
        ++g_st.lightRefused;
        return;
    }
    ++g_st.lightIn;
}

void RestoreLight(int parity) {
    if (!g_lightSwap[parity].installed) return;
    uint8_t slot[kBufferObject];
    if (!Read(LightAt(parity), slot, sizeof(slot))) return;
    if (RestoreObject(slot, g_light[parity], &g_lightSwap[parity])) {
        Write(LightAt(parity), slot, sizeof(slot));
        ++g_st.lightBack;
    } else {
        ++g_st.lightRemade;
    }
}

void RestoreAll() {
    for (int p = 0; p < 2; ++p) {
        RestoreStreams(p);
        RestoreLight(p);
    }
}

// --- The view values ----------------------------------------------------------------------------

void BankViews() {
    bool ok = true;
    for (int i = 0; i < kViewWindows; ++i) ok = ok && Read(g_base + kViewBank[i], g_viewBanked[i], kViewWindow);
    g_viewValid = ok;
    if (!ok) ++g_st.unread;
}

void CompareViews(bool restore) {
    if (!g_viewValid) return;
    g_viewValid = false;
    ++g_st.compared;
    for (int i = 0; i < kViewWindows; ++i) {
        uint8_t now[kViewWindow];
        if (!Read(g_base + kViewBank[i], now, kViewWindow)) {
            ++g_st.unread;
            continue;
        }
        int restored = 0;
        const WindowDiff d = CompareWindow(g_viewBanked[i], now, kViewWindow, restore, &restored);
        if (d.changed) {
            ++g_st.changedTicks[i];
            if (g_st.first[i] < 0 || d.first < g_st.first[i]) g_st.first[i] = d.first;
            if (d.changed > g_st.worstChanged[i]) g_st.worstChanged[i] = d.changed;
            g_st.pointerWords[i] += static_cast<uint64_t>(d.pointers);
        }
        if (restored && Write(g_base + kViewBank[i], now, kViewWindow)) {
            g_st.restoredWords += static_cast<uint64_t>(restored);
        }
    }
}

// --- The hook: the scheduler's begin, just before the AA streams' reset ------------------------

void OnReset(SafetyHookContext&) {
    const int32_t counter = Counter();
    const int sp = StreamParity(counter);
    if (!g_right) {
        // The left render's (the tick's own) frame begin. A swap of this parity still in means
        // the frame end's hook did not put it back (two ticks without one): back now, before the
        // reset, so the left eye renders on the game's own.
        if (sp == 0 || sp == 1) {
            if (g_streamSwap[sp].installed) {
                RestoreStreams(sp);
                ++g_st.streamsLate;
            }
        }
        const int lp = LightParity(counter);
        if (g_lightSwap[lp].installed) RestoreLight(lp);
        if (g_viewBank.load(std::memory_order_relaxed) != static_cast<uint8_t>(ViewBank::Off)) {
            BankViews();
        } else {
            g_viewValid = false;
        }
        return;
    }
    ++g_st.rights;
    g_lastParity = sp;
    if (g_ownStreams.load(std::memory_order_relaxed) && (sp == 0 || sp == 1) && g_places.streams) {
        InstallStreams(sp);
    }
    if (g_ownLight.load(std::memory_order_relaxed) && g_places.light) {
        InstallLight(LightParity(counter));
    }
}

void LogWords(const Words& w) {
    Log("sync stereo: B12-A words: own_streams=%d (%s), own_light=%d (%s), view_bank=%s (%s)",
        w.ownStreams ? 1 : 0,
        !g_hooked || !g_places.streams
            ? "its places were NOT found or hooked: does nothing"
        : w.ownStreams ? "the right eye writes its own 12 instance streams per parity"
                       : "both eyes on the AA object's streams, as before",
        w.ownLight ? 1 : 0,
        !g_hooked || !g_places.light
            ? "its places were NOT found or hooked: does nothing"
        : w.ownLight ? "the right eye uploads into its own shadow/light buffer"
                     : "both eyes on the game's shadow/light buffer, as before",
        ViewBankName(w.viewBank),
        !g_hooked ? "the hook was NOT made: does nothing"
        : w.viewBank == ViewBank::Restore
            ? "the spec's view values banked at the left eye's frame begin, changed words put "
              "back before the right eye's render (places NOT verified)"
        : w.viewBank == ViewBank::Probe
            ? "the spec's view values banked and compared only (nothing written)"
            : "not watched");
}

void Summary(uint64_t now) {
    if (now - g_lastLog < kLogEveryMs) return;
    g_lastLog = now;
    const Words w = [] {
        std::lock_guard lock(g_wordsLock);
        return g_words;
    }();
    const bool any = w.ownStreams || w.ownLight || w.viewBank != ViewBank::Off ||
                     g_st.streamsIn || g_st.lightIn || g_st.compared;
    if (!any) {
        g_st = Stats{};
        return;
    }
    using u = unsigned long long;
    // The buffers the engine hung on the right eye's streams (their +0x10 counts).
    int buffers = 0;
    for (int p = 0; p < 2; ++p) {
        if (!g_streamsMade[p]) continue;
        for (int i = 0; i < kStreams; ++i) buffers += ReadI32(g_streams[p][i] + 0x10);
    }
    Log("sync stereo: B12-A 10 s: own_streams=%d: %llu right renders on their own streams (%llu "
        "refused), put back %llu (%llu slots the game had written again kept, %llu put back late), "
        "%d engine buffers on them; own_light=%d: %llu right renders on their own light buffer "
        "(%llu refused), put back %llu (%llu remade by the game), made %d of 2%s; %llu second "
        "renders seen at their frame begin (parity %d)",
        w.ownStreams ? 1 : 0, u(g_st.streamsIn), u(g_st.streamsRefused), u(g_st.streamsBack),
        u(g_st.streamSlotsKept), u(g_st.streamsLate), buffers, w.ownLight ? 1 : 0, u(g_st.lightIn),
        u(g_st.lightRefused), u(g_st.lightBack), u(g_st.lightRemade),
        (g_lightMade[0] ? 1 : 0) + (g_lightMade[1] ? 1 : 0), g_lightFailed ? " (making FAILED)" : "",
        u(g_st.rights), g_lastParity);
    if (w.viewBank != ViewBank::Off || g_st.compared) {
        char windows[600] = "";
        size_t at = 0;
        for (int i = 0; i < kViewWindows && at < sizeof(windows); ++i) {
            const int n = snprintf(windows + at, sizeof(windows) - at,
                                   "%s%s: %llu ticks changed (up to %d words, first at +0x%X, %llu "
                                   "in pointers)",
                                   i ? "; " : "", kViewNames[i], u(g_st.changedTicks[i]),
                                   g_st.worstChanged[i], g_st.first[i] < 0 ? 0 : g_st.first[i],
                                   u(g_st.pointerWords[i]));
            if (n > 0) at += static_cast<size_t>(n);
        }
        Log("sync stereo: B12-A 10 s: view_bank=%s: %llu ticks compared (%llu unread), %llu words "
            "put back; %s",
            ViewBankName(w.viewBank), u(g_st.compared), u(g_st.unread), u(g_st.restoredWords),
            windows);
    }
    g_st = Stats{};
}

}  // namespace

void Prepare(uintptr_t base, const Places& places) {
    g_base = base;
    g_places = places;
    if (places.streams) {
        g_resetHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kResetSite), &OnReset);
        g_hooked = static_cast<bool>(g_resetHook);
    }
    Log("sync stereo: B12-A the AA object's streams (reset +0x%X at +0x%X, slots +0x%X, counter "
        "%% 2) %s; the shadow/light buffers (+0x%X, counter & 1, upload +0x%X) %s",
        kStreamReset, kResetSite, kStreamSlots,
        g_hooked ? "found and hooked" : places.streams ? "found but NOT hooked" : "NOT found",
        kLightBuffersAt, kLightUpload,
        places.light && g_hooked ? "found" : places.light ? "found, but the hook is missing" : "NOT found");
}

void OnWords(bool there, const std::string& text) {
    const Words w = ParseWords(there, text);
    bool changed = false;
    {
        std::lock_guard lock(g_wordsLock);
        changed = !g_wordsSeen || !Same(w, g_words);
        g_words = w;
        g_wordsSeen = true;
    }
    g_ownStreams.store(w.ownStreams, std::memory_order_relaxed);
    g_ownLight.store(w.ownLight, std::memory_order_relaxed);
    g_viewBank.store(static_cast<uint8_t>(w.viewBank), std::memory_order_relaxed);
    if (changed) LogWords(w);
}

void BeforeSecond() {
    if (!g_hooked) return;
    const uint8_t v = g_viewBank.load(std::memory_order_relaxed);
    if (v != static_cast<uint8_t>(ViewBank::Off)) {
        CompareViews(v == static_cast<uint8_t>(ViewBank::Restore));
    }
    g_right = true;
}

void AfterSecond() {
    g_right = false;
}

void AtFrameEnd(uint64_t now) {
    if (!g_hooked) return;
    g_right = false;
    RestoreAll();
    Summary(now);
}

}  // namespace tsv::stereobuf
