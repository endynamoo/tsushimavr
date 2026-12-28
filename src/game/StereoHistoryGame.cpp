#include "game/StereoHistoryGame.h"

#include <windows.h>

#include <atomic>
#include <cstring>
#include <mutex>
#include <thread>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "game/StereoHistory.h"
#include "game/SyncStereoGame.h"
#include "platform/FrameTimeMeter.h"
#include "render/FrameCapture.h"

namespace tsv::stereohistory {
namespace {

std::atomic<bool> g_installed{false};
uintptr_t g_base = 0;
Found g_found;

// The words now (OnText), as atomics for the hooks' threads.
std::atomic<bool> g_keepLeft{false};
std::atomic<bool> g_keyFrame{false};
std::atomic<bool> g_pacePair{false};
std::atomic<bool> g_hangGuard{false};
Words g_words;           // game thread (OnText)
bool g_eyeSizeAtStart = false;

SafetyHookMid g_taaHook;
SafetyHookMid g_presentHook;
std::atomic<bool> g_taaHooked{false};
std::atomic<bool> g_presentHooked{false};

// Counted for the 10 s line, any thread.
std::atomic<uint64_t> g_taaSkipped{0};       // right-eye copies into the TAA history skipped
std::atomic<uint64_t> g_taaLeftWrites{0};    // the first render's copies (left eye's)
std::atomic<uint64_t> g_leftOwnPrev{0};      // left eye's temporal updates given its own camera
std::atomic<uint64_t> g_keyCounts[5];        // by Key
std::atomic<uint64_t> g_ordinals[3];         // presents at place 0, 1, 2+
std::atomic<int64_t> g_idMinusNewest{0};     // the last present id - the newest record's frame
std::atomic<uint64_t> g_paceSkips{0};
std::atomic<uint64_t> g_paceSkipsSecond{0};  // of them the second render's wait on the game's thread
std::atomic<uint64_t> g_hangs{0};
std::atomic<uint64_t> g_worstHangMs{0};
std::atomic<bool> g_historyEyes{false};

// history_eyes=1: the right eye's own copy of each temporal set (kHistorySets), made once.
bool g_historyFound = false;      // its places checked at start
bool g_madeTried = false;         // game thread
alignas(16) uint8_t g_copies[4][kSetSize];
bool g_copyOk[4] = {};
bool g_groupOk[2] = {};
std::atomic<bool> g_eyesWorking{false};  // some group made and usable
bool g_swapped[4] = {};          // game thread: swapped in for the right eye now
bool g_firstSwap = true;
int g_ownGroups = 0;             // game thread: groups swapped in for this right render, kept (not their first use)
std::atomic<uint64_t> g_swaps{0};       // right renders with their own targets
std::atomic<uint64_t> g_swapFaults{0};

uint64_t g_lastSummary = 0;
bool g_guardKeptLogged = false;

// The camera's records by (frame counter, eye).
std::mutex g_viewsLock;
KeyedViews<capture::RenderedView> g_views;

// The present's frame id on its thread: set by the wrapper's hook just before Present, taken by
// NotePresent (the Present hook's callback, the same thread, inside that call).
thread_local bool t_haveId = false;
thread_local uint32_t t_id = 0;
// The present being handled on this thread (NotePresent): its id and place.
thread_local bool t_presentHasId = false;
thread_local uint32_t t_presentId = 0;
thread_local int t_presentOrdinal = 0;
// Places are counted per id across the presenting threads (one at a time in practice).
std::mutex g_ordinalLock;
PresentOrdinal g_ordinal;

template <typename T>
bool ReadValue(uintptr_t at, T* out) {
    if (at < 0x10000) return false;
    __try {
        *out = *reinterpret_cast<const T*>(at);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CheckHistory(const uint8_t* image, size_t size) {
    __try {
        return HistoryPlacesFound(image, size);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CheckImage(const uint8_t* image, size_t size, Found* out) {
    __try {
        *out = CheckPlaces(image, size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

uint32_t Counter() {
    uint32_t counter = 0;
    if (!g_found.counter) return 0;
    ReadValue(g_base + kFrameCounter, &counter);
    return counter;
}

using SetCtorFn = void*(__fastcall*)(void* set);
using SetFromTemplateFn = void(__fastcall*)(void* pool, int index, int zero, void* set);
using SetCreateFn = void(__fastcall*)(void* set, int sizeClass, int count, const uint32_t* formats,
                                      int flags, void* a, void* b, int c, int d);
using ListPushFn = void(__fastcall*)(void* list, void* const* item);

// One copy made the game's own way (StereoHistory.h kHistorySets). False on a fault.
bool MakeCopy(const HistorySet& h, uint8_t* copy) {
    __try {
        reinterpret_cast<SetCtorFn>(g_base + kSetCtor)(copy);
        uint32_t format = 0;
        switch (h.made) {
            case Made::Template5:
                reinterpret_cast<SetFromTemplateFn>(g_base + kSetFromTemplate)(
                    reinterpret_cast<void*>(g_base + kTemplatePool), 5, 0, copy);
                break;
            case Made::Format81:
                format = 0x81;
                break;
            case Made::SeFirst:
                format = *reinterpret_cast<const uint32_t*>(g_base + kSeFormat) & ~0xCu;
                break;
            case Made::SeSecond:
                format = 0x41;
                break;
        }
        if (h.made != Made::Template5) {
            reinterpret_cast<SetCreateFn>(g_base + kSetCreate)(copy, 1, 1, &format, 0x29, nullptr,
                                                               nullptr, 1, 1);
        }
        if (h.listed) {
            void* item = copy;
            reinterpret_cast<ListPushFn>(g_base + kListPush)(
                reinterpret_cast<void*>(g_base + kAaObject + kSetList), &item);
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadSet(uintptr_t at, uint8_t* out) {
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(at), kSetSize);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Swaps a set of the AA object with its copy, byte for byte.
bool SwapSet(uintptr_t game, uint8_t* copy) {
    static uint8_t temp[kSetSize];
    __try {
        std::memcpy(temp, reinterpret_cast<const void*>(game), kSetSize);
        std::memcpy(reinterpret_cast<void*>(game), copy, kSetSize);
        std::memcpy(copy, temp, kSetSize);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Makes the right eye's copies once (game thread, between renders). Each group is used only
// when all its copies were made with the game's shape and no set points into itself.
void MakeCopies() {
    if (g_madeTried) return;
    g_madeTried = true;
    if (!g_historyFound) {
        Log("sync stereo: B12-C history_eyes: its places were NOT all found: nothing made, each "
            "eye shares the game's targets");
        return;
    }
    const uintptr_t aa = g_base + kAaObject;
    for (int i = 0; i < 4; ++i) {
        const HistorySet& h = kHistorySets[i];
        uint8_t game[kSetSize];
        int32_t gameTextures = 0, copyTextures = 0;
        if (!ReadSet(aa + h.offset, game)) continue;
        std::memcpy(&gameTextures, game + kSetTextures, sizeof(gameTextures));
        if (gameTextures <= 0) {
            Log("sync stereo: B12-C history_eyes: %s has no textures yet: not made", h.what);
            continue;
        }
        if (!MakeCopy(h, g_copies[i])) {
            Log("sync stereo: B12-C history_eyes: making the right eye's %s FAULTED", h.what);
            continue;
        }
        std::memcpy(&copyTextures, g_copies[i] + kSetTextures, sizeof(copyTextures));
        const bool shape = SameShape(gameTextures, copyTextures);
        const bool movable =
            NoSelfPointers(game, kSetSize, aa + h.offset) &&
            NoSelfPointers(g_copies[i], kSetSize, reinterpret_cast<uintptr_t>(g_copies[i]));
        g_copyOk[i] = shape && movable;
        Log("sync stereo: B12-C history_eyes: the right eye's %s made (%d textures, the game's %d)%s",
            h.what, copyTextures, gameTextures,
            g_copyOk[i]  ? ""
            : !shape     ? ": NOT used (another shape)"
                         : ": NOT used (the set points into itself, it cannot be moved)");
    }
    for (int g = 0; g < 2; ++g) {
        bool all = true;
        for (int i = 0; i < 4; ++i) {
            if (kHistorySets[i].group == g && !g_copyOk[i]) all = false;
        }
        g_groupOk[g] = all;
    }
    g_eyesWorking.store(g_groupOk[0] || g_groupOk[1], std::memory_order_release);
    Log("sync stereo: B12-C history_eyes: the TAA's targets %s, the screen effect's %s",
        g_groupOk[0] ? "each eye its own" : "shared (as before)",
        g_groupOk[1] ? "each eye its own" : "shared (as before)");
}

// AA resolve's copy into the TAA history (kTaaCopy): skipped in the second render with
// history_keep=left, so the history keeps the left eye's image.
void OnTaaCopy(SafetyHookContext& ctx) {
    if (!syncstereo::InSecondRender()) {
        g_taaLeftWrites.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    if (!SkipsRightCopy(g_keepLeft.load(std::memory_order_relaxed),
                        g_historyEyes.load(std::memory_order_relaxed) &&
                            g_groupOk[0])) {
        return;
    }
    g_taaSkipped.fetch_add(1, std::memory_order_relaxed);
    ctx.rip = g_base + kTaaCopy.after;
}

// The Present wrapper, just before Present: its frame id (ebx) for this thread.
void OnPresentId(SafetyHookContext& ctx) {
    t_id = static_cast<uint32_t>(ctx.rbx);
    t_haveId = true;
}

// The hang watch: a second render that has run kHangMs without finishing is logged (and
// flushed, so the log has it if the game is then closed by force). With hang_guard=1 the crash
// guard is still there, so the next start sees it (B8).
void HangWatch() {
    frametime::NameThread(L"TsushimaVR hang watch");
    uint64_t since = 0;
    uint64_t runsAt = 0;
    uint64_t lastLog = 0;
    bool fellBack = false, bailedOut = false;  // fix/ns-hang-jobs: the hang guard (once a run)
    for (;;) {
        Sleep(250);
        const uint64_t now = GetTickCount64();
        const bool inSecond = syncstereo::InSecondRender();
        const uint64_t runs = syncstereo::CurrentStatus().secondRenders;
        if (!inSecond || runs != runsAt) {
            since = inSecond ? now : 0;
            runsAt = runs;
            continue;
        }
        if (since == 0) since = now;
        if (!Hung(since, now)) continue;
        const uint64_t ms = now - since;
        // fix/ns-hang-jobs: the hang guard, the whole run (StereoHistory.h HangGuardStep).
        const HangStep step = HangGuardStep(ms, fellBack, bailedOut);
        if (step == HangStep::FallBack) {
            fellBack = true;
            syncstereo::HangFallBack(ms, ::tsv::syncstereo::SecondRenderStep());
        } else if (step == HangStep::BailOut) {
            fellBack = bailedOut = true;
            syncstereo::HangBailOut(ms, ::tsv::syncstereo::SecondRenderStep());
        }
        uint64_t worst = g_worstHangMs.load(std::memory_order_relaxed);
        if (ms > worst) g_worstHangMs.store(ms, std::memory_order_relaxed);
        if (lastLog == 0 || now - lastLog >= kHangLogEveryMs) {
            lastLog = now;
            g_hangs.fetch_add(1, std::memory_order_relaxed);
            Log("sync stereo: B12-C HANG: the second render has run %llu ms without finishing "
                "(in its call %s; %llu second renders so far); hang_guard=%d: %s",
                static_cast<unsigned long long>(ms), ::tsv::syncstereo::SecondRenderStep(),
                static_cast<unsigned long long>(runs),
                g_hangGuard.load() ? 1 : 0,
                g_hangGuard.load() ? "the crash guard is kept, the next start will know"
                                   : "the crash guard is only there in the first stretch, the "
                                     "hang guard (AER at 10 s, closed at 60 s) the whole run");
            LogFlush();
        }
    }
}

const char* KeyName(int k) {
    switch (static_cast<Key>(k)) {
        case Key::Keyed: return "keyed";
        case Key::NoId: return "no id on the thread";
        case Key::NoRecord: return "no record for (id, place)";
        case Key::Extra: return "a third present";
        default: return "off";
    }
}

void LogWords(const Words& w, const char* when) {
    Log("sync stereo: B12-C words (%s): history_keep=%s (%s), present_key=%s (%s), pace=%s (%s), "
        "eye_size=%d (%s), hang_guard=%d (%s)",
        when, w.keepLeft ? "left" : "off",
        !g_taaHooked.load()  ? "its place NOT found: nothing"
        : w.keepLeft         ? "the right eye leaves the TAA history to the left eye"
                             : "each render writes the TAA history, as before",
        w.keyFrame ? "frame" : "count",
        !g_presentHooked.load() ? "the wrapper's frame id NOT found: by count"
        : w.keyFrame            ? "each present finds its eye by the engine's frame id"
                                : "one present after the other, as before",
        w.pacePair ? "pair" : "present",
        w.pacePair ? "the cap waits once a pair, at the headset's rate"
                   : "every present waits on the grid, as before",
        w.eyeSize ? 1 : 0,
        g_eyeSizeAtStart ? "the headset's eye size (from start)"
                         : "read at start only: the game's own size this run",
        w.hangGuard ? 1 : 0,
        w.hangGuard ? "the crash guard kept for the whole run" : "the first stretch only");
    Log("sync stereo: B12-C words (%s): history_eyes=%d (%s)", when, w.historyEyes ? 1 : 0,
        !g_historyFound   ? "its places NOT found: nothing"
        : w.historyEyes   ? "the right eye's own TAA and screen effect targets (made once)"
                          : "the eyes share the game's targets, as before");
}

void Summary(uint64_t now) {
    const auto x = [](std::atomic<uint64_t>& a) {
        return static_cast<unsigned long long>(a.exchange(0, std::memory_order_relaxed));
    };
    unsigned long long keys[5];
    for (int i = 0; i < 5; ++i) keys[i] = x(g_keyCounts[i]);
    const unsigned long long o0 = x(g_ordinals[0]), o1 = x(g_ordinals[1]), o2 = x(g_ordinals[2]);
    Log("sync stereo: B12-C 10 s: history_keep=%s: %llu left-eye copies into the TAA history, %llu "
        "right-eye copies skipped, %llu left temporal updates given the left eye's own camera; "
        "present_key=%s: presents at place 0/1/2+ %llu/%llu/%llu, %s %llu, %s %llu, %s %llu, %s "
        "%llu (the last id - the newest record %lld); pace=%s: %llu right-eye presents not "
        "paced (%llu of them the second render's wait on the game's thread); hang_guard=%d: %llu "
        "hangs logged (worst %llu ms)",
        g_keepLeft.load() ? "left" : "off", x(g_taaLeftWrites), x(g_taaSkipped),
        x(g_leftOwnPrev), g_keyFrame.load() ? "frame" : "count", o0, o1, o2, KeyName(1), keys[1],
        KeyName(2), keys[2], KeyName(3), keys[3], KeyName(4), keys[4],
        static_cast<long long>(g_idMinusNewest.load(std::memory_order_relaxed)),
        g_pacePair.load() ? "pair" : "present", x(g_paceSkips), x(g_paceSkipsSecond),
        g_hangGuard.load() ? 1 : 0,
        x(g_hangs), static_cast<unsigned long long>(g_worstHangMs.exchange(0)));
    Log("sync stereo: B12-C 10 s: history_eyes=%d: %llu right renders with their own targets "
        "(TAA %s, screen effect %s), %llu swaps that FAULTED",
        g_historyEyes.load() ? 1 : 0, x(g_swaps),
        g_groupOk[0] ? "own" : g_madeTried ? "shared" : "not made",
        g_groupOk[1] ? "own" : g_madeTried ? "shared" : "not made", x(g_swapFaults));
    g_lastSummary = now;
}

void Store(const Words& w) {
    g_keepLeft.store(w.keepLeft, std::memory_order_relaxed);
    g_keyFrame.store(w.keyFrame, std::memory_order_relaxed);
    g_pacePair.store(w.pacePair, std::memory_order_relaxed);
    g_hangGuard.store(w.hangGuard, std::memory_order_relaxed);
    g_historyEyes.store(w.historyEyes, std::memory_order_relaxed);
}

}  // namespace

void Install(uintptr_t base, const std::wstring&, const std::string& text) {
    if (!base || g_installed.exchange(true)) return;
    g_base = base;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    const size_t size = nt->OptionalHeader.SizeOfImage;
    if (!CheckImage(reinterpret_cast<const uint8_t*>(base), size, &g_found)) g_found = Found{};
    g_historyFound = CheckHistory(reinterpret_cast<const uint8_t*>(base), size);
    g_words = ParseWords(text);
    g_eyeSizeAtStart = g_words.eyeSize;
    Store(g_words);
    if (g_found.taaCopy) {
        g_taaHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kTaaCopy.hook), &OnTaaCopy);
    }
    g_taaHooked.store(static_cast<bool>(g_taaHook), std::memory_order_release);
    if (g_found.presentId && g_found.counter) {
        g_presentHook =
            safetyhook::create_mid(reinterpret_cast<void*>(base + kPresentId.hook), &OnPresentId);
    }
    g_presentHooked.store(static_cast<bool>(g_presentHook), std::memory_order_release);
    Log("sync stereo: B12-C places: %s (+0x%X) %s; %s (+0x%X) %s; the frame counter (+0x%X) %s",
        kTaaCopy.what, kTaaCopy.hook,
        g_taaHooked.load() ? "found and hooked" : g_found.taaCopy ? "found, NOT hooked" : "NOT found",
        kPresentId.what, kPresentId.hook,
        g_presentHooked.load()                  ? "found and hooked"
        : g_found.presentId && g_found.counter  ? "found, NOT hooked"
                                                : "NOT found",
        kFrameCounter, g_found.counter ? "found" : "NOT found");
    LogWords(g_words, "at start");
    std::thread(HangWatch).detach();
    g_lastSummary = GetTickCount64();
}

void OnText(const std::string& text, uint64_t now) {
    if (!g_installed.load(std::memory_order_acquire)) return;
    const Words w = ParseWords(text);
    if (!Same(w, g_words)) {
        g_words = w;
        Store(w);
        if (!w.keyFrame) {
            std::lock_guard lock(g_viewsLock);
            g_views.Clear();
        }
        LogWords(w, "changed");
    }
    if (w.historyEyes) MakeCopies();
    if (now - g_lastSummary >= 10000) Summary(now);
}

bool OwnPreviousCamera(int phase) {
    if (!g_installed.load(std::memory_order_acquire)) return false;
    const bool keepLeft =
        g_taaHooked.load(std::memory_order_relaxed) && g_keepLeft.load(std::memory_order_relaxed);
    const bool eyes = g_historyEyes.load(std::memory_order_relaxed) &&
                      g_eyesWorking.load(std::memory_order_acquire);
    if (!OwnPrevious(phase, keepLeft, eyes)) return false;
    if (phase == 0) g_leftOwnPrev.fetch_add(1, std::memory_order_relaxed);
    return true;
}

void RightBegin(uintptr_t camera, bool rightEye) {
    if (!g_installed.load(std::memory_order_acquire) || !rightEye ||
        !g_historyEyes.load(std::memory_order_relaxed) ||
        !g_eyesWorking.load(std::memory_order_acquire)) {
        return;
    }
    const uintptr_t aa = g_base + kAaObject;
    bool any = false;
    for (int i = 0; i < 4; ++i) {
        if (!g_groupOk[kHistorySets[i].group]) continue;
        if (SwapSet(aa + kHistorySets[i].offset, g_copies[i])) {
            g_swapped[i] = true;
            any = true;
        } else {
            g_swapFaults.fetch_add(1, std::memory_order_relaxed);
        }
    }
    if (!any) return;
    g_swaps.fetch_add(1, std::memory_order_relaxed);
    int groups = 0;
    for (int i = 0; i < 4; ++i) {
        if (g_swapped[i]) groups |= 1 << kHistorySets[i].group;
    }
    g_ownGroups = g_firstSwap ? 0 : groups;
    // The copies' first use: nothing in them yet, so this render's temporal passes start over
    // (the game's camera cut, as set cut +0x806D80 writes it; the tick clears it at step 47).
    if (g_firstSwap && camera) {
        g_firstSwap = false;
        __try {
            int32_t* word = reinterpret_cast<int32_t*>(camera + 0x7D8);
            if (*word < 1) *word = 1;
            *reinterpret_cast<uint8_t*>(camera + 0x7DC) = 1;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
        Log("sync stereo: B12-C history_eyes: the right eye's own targets used for the first time "
            "(a camera cut for this render: they start empty)");
    }
}

int RightOwnGroups() {
    return g_ownGroups;
}

void RightEnd() {
    g_ownGroups = 0;
    const uintptr_t aa = g_base + kAaObject;
    for (int i = 0; i < 4; ++i) {
        if (!g_swapped[i]) continue;
        g_swapped[i] = false;
        if (!SwapSet(aa + kHistorySets[i].offset, g_copies[i])) {
            g_swapFaults.fetch_add(1, std::memory_order_relaxed);
        }
    }
}

bool ClearsGuardNow() {
    if (!g_installed.load(std::memory_order_acquire)) return true;
    const bool clears = ClearsGuard(g_hangGuard.load(std::memory_order_relaxed));
    if (!clears && !g_guardKeptLogged) {
        g_guardKeptLogged = true;
        Log("sync stereo: B12-C hang_guard=1: the crash guard (native_stereo_try.txt) is kept for "
            "the whole run: a hang or crash at any time counts at the next start (a normal close "
            "does not)");
    }
    return clears;
}

void NoteView(int eye, const capture::RenderedView& view) {
    if (!g_presentHooked.load(std::memory_order_relaxed) ||
        !g_keyFrame.load(std::memory_order_relaxed)) {
        return;
    }
    const uint32_t frame = Counter();
    std::lock_guard lock(g_viewsLock);
    g_views.Put(frame, eye, view);
}

void NotePresent() {
    t_presentHasId = false;
    if (!g_presentHooked.load(std::memory_order_relaxed)) return;
    if (!t_haveId) return;
    t_haveId = false;
    t_presentHasId = true;
    t_presentId = t_id;
    {
        std::lock_guard lock(g_ordinalLock);
        t_presentOrdinal = g_ordinal.Next(t_id);
    }
    g_ordinals[t_presentOrdinal > 1 ? 2 : t_presentOrdinal].fetch_add(1, std::memory_order_relaxed);
}

void KeyedView(capture::RenderedView* view, bool pairsPerTick) {
    if (!view || !g_presentHooked.load(std::memory_order_relaxed) || !pairsPerTick) return;
    const bool on = g_keyFrame.load(std::memory_order_relaxed);
    bool found = false;
    capture::RenderedView keyed;
    if (on && t_presentHasId && t_presentOrdinal <= 1) {
        std::lock_guard lock(g_viewsLock);
        found = g_views.Get(t_presentId, t_presentOrdinal, &keyed);
        g_idMinusNewest.store(static_cast<int64_t>(static_cast<int32_t>(t_presentId - g_views.Newest())),
                              std::memory_order_relaxed);
    }
    const Key key = KeyFor(on, t_presentHasId, t_presentOrdinal, found);
    g_keyCounts[static_cast<int>(key)].fetch_add(1, std::memory_order_relaxed);
    if (key == Key::Keyed) *view = keyed;
}

bool PaceSkipsThisPresent(bool pairsPerTick, bool secondRender) {
    // The game-thread wait (secondRender) needs no present id: it is known without the hook.
    if (!secondRender && !g_presentHooked.load(std::memory_order_relaxed)) return false;
    const bool byId = t_presentHasId && t_presentOrdinal >= 1;
    if (!PaceSkips(g_pacePair.load(std::memory_order_relaxed), pairsPerTick, t_presentHasId,
                   t_presentOrdinal, secondRender)) {
        return false;
    }
    g_paceSkips.fetch_add(1, std::memory_order_relaxed);
    if (!byId) {
        g_paceSkipsSecond.fetch_add(1, std::memory_order_relaxed);
        static std::atomic<bool> told{false};
        if (!told.exchange(true, std::memory_order_relaxed)) {
            Log("fps cap: pace=pair: the cap waits on the game's thread (its frame-generation call): a "
                "pair's second render goes at once, so a pair takes one slot of the headset's rate (it "
                "took two: the pairs ran at half the cap)");
        }
    }
    return true;
}

}  // namespace tsv::stereohistory
