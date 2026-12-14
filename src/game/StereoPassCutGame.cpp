// Native stereo, our camera cut narrowed to chosen passes (StereoPassCut.h, docs/NATIVE-STEREO.md
// B13-cut):
//   cut_pass=all|none|<list>   which readers of the main camera's cut see history_cut='s cut
//   ao_fresh=1                 the game's SSAO without its history while pairs run

#include "game/StereoPassCutGame.h"

#include <windows.h>

#include <array>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <utility>

#include <safetyhook.hpp>

#include "common/Log.h"

namespace tsv::syncstereo::passcut {
namespace {

uintptr_t g_base = 0;
safetyhook::MidHook g_hooks[kSiteCount];
uint64_t g_hooked = 0;  // bit i: kSites[i] hooked

std::mutex g_wordsLock;
Words g_words;  // under g_wordsLock
bool g_applied = false;
std::atomic<uint64_t> g_chosen{kAllPasses};
std::atomic<bool> g_aoFresh{false};
std::atomic<uint32_t> g_lastSecond{0};  // the tick of the last second render
std::atomic<bool> g_anySecond{false};

std::atomic<int> g_render{0};
constexpr uint32_t kNone = 0xFFFFFFFFu;
std::atomic<uint32_t> g_ownAt[2] = {kNone, kNone};  // the tick our cut was written for each render

// fix/ns-right-fsr-missing: the passes whose history is the right eye's own in this render.
std::atomic<uint64_t> g_own{0};
std::atomic<uint64_t> g_ownLogged{~0ull};
std::atomic<bool (*)()> g_fogOwnNow{nullptr};

struct Counts {
    std::atomic<uint64_t> seen[kPassCount] = {};    // our cut read, the pass chosen
    std::atomic<uint64_t> hidden[kPassCount] = {};  // our cut read, hidden
    std::atomic<uint64_t> kept[kPassCount] = {};    // ... hidden because its history is the eye's own
    std::atomic<uint64_t> forced[kPassCount] = {};  // ao_fresh=1: a cut read where none was
    std::atomic<uint64_t> notes{0}, gameCuts{0};
};
Counts g_n;

bool ReadBytes(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

uintptr_t& Reg(SafetyHookContext& ctx, int n) {
    switch (n & 15) {
        case 0: return ctx.rax;
        case 1: return ctx.rcx;
        case 2: return ctx.rdx;
        case 3: return ctx.rbx;
        case 4: return ctx.rsp;
        case 5: return ctx.rbp;
        case 6: return ctx.rsi;
        case 7: return ctx.rdi;
        case 8: return ctx.r8;
        case 9: return ctx.r9;
        case 10: return ctx.r10;
        case 11: return ctx.r11;
        case 12: return ctx.r12;
        case 13: return ctx.r13;
        case 14: return ctx.r14;
        default: return ctx.r15;
    }
}

// The cut this render reads is ours alone (history_cut= wrote it this tick, the game had none).
bool OwnNow(uint32_t counter) {
    const int phase = g_render.load(std::memory_order_acquire) ? 1 : 0;
    const uint32_t at = g_ownAt[phase].load(std::memory_order_acquire);
    return at != kNone && counter == at;
}

// The read done by the hook in the instruction's place: `value` as the camera's field.
void Emulate(SafetyHookContext& ctx, const Site& s, uint32_t value) {
    uint64_t regs[16];
    for (int r = 0; r < 16; ++r) regs[r] = Reg(ctx, r);
    const Effect e = ReadEffect(s, ctx.rflags, regs, value);
    ctx.rflags = static_cast<uintptr_t>(e.flags);
    if (e.writeReg) Reg(ctx, e.reg) = static_cast<uintptr_t>(e.value);
    ctx.rip = g_base + s.rva + s.len;
}

template <int I>
void OnRead(SafetyHookContext& ctx) {
    const Site& s = kSites[I];
    const bool aoFresh = g_aoFresh.load(std::memory_order_relaxed) && (kAoPasses & (1ull << s.pass));
    if (!aoFresh && g_ownAt[0].load(std::memory_order_relaxed) == kNone &&
        g_ownAt[1].load(std::memory_order_relaxed) == kNone) {
        return;  // nothing of ours this tick: the game's read
    }
    uint32_t counter = 0;
    uintptr_t main = 0;
    if (!ReadBytes(g_base + kFrameCounter, &counter, sizeof(counter)) ||
        !ReadBytes(g_base + kMainCamera, &main, sizeof(main)) || !main ||
        Reg(ctx, s.base) != main) {
        return;
    }
    if (OwnNow(counter)) {
        uint64_t own = g_render.load(std::memory_order_acquire) ? g_own.load(std::memory_order_acquire) : 0;
        if ((kFogPass & (1ull << s.pass)) && g_render.load(std::memory_order_acquire)) {
            const auto fogOwnNow = g_fogOwnNow.load(std::memory_order_acquire);
            if (fogOwnNow && fogOwnNow()) own |= kFogPass;
        }
        const uint64_t chosen = g_chosen.load(std::memory_order_relaxed);
        if (HiddenWithOwn(chosen, own, s.pass, true) &&
            !Forced(aoFresh, s.pass,
                    PairsRun(counter, g_lastSecond.load(std::memory_order_relaxed),
                             g_anySecond.load(std::memory_order_relaxed)))) {
            Emulate(ctx, s, 0);
            g_n.hidden[s.pass].fetch_add(1, std::memory_order_relaxed);
            if (!Hidden(chosen, s.pass, true)) g_n.kept[s.pass].fetch_add(1, std::memory_order_relaxed);
        } else {
            g_n.seen[s.pass].fetch_add(1, std::memory_order_relaxed);
        }
        return;
    }
    // ao_fresh=1: the SSAO reads a cut where the camera has none (a game cut is read as it is).
    if (!Forced(aoFresh, s.pass,
                PairsRun(counter, g_lastSecond.load(std::memory_order_relaxed),
                         g_anySecond.load(std::memory_order_relaxed)))) {
        return;
    }
    int32_t word = 0;
    uint8_t byte = 0;
    if (!ReadBytes(main + kCut, &word, sizeof(word)) ||
        !ReadBytes(main + kCutByte, &byte, sizeof(byte)) || word != 0 || byte != 0) {
        return;
    }
    Emulate(ctx, s, 1u);  // the word and the byte both 1, as set cut +0x806D80 writes them
    g_n.forced[s.pass].fetch_add(1, std::memory_order_relaxed);
}

using ReadFn = void (*)(SafetyHookContext&);
template <size_t... I>
constexpr auto MakeFns(std::index_sequence<I...>) {
    return std::array<ReadFn, sizeof...(I)>{&OnRead<static_cast<int>(I)>...};
}
constexpr auto kFns = MakeFns(std::make_index_sequence<kSiteCount>{});

unsigned long long Take(std::atomic<uint64_t>& n) {
    return static_cast<unsigned long long>(n.exchange(0, std::memory_order_relaxed));
}

}  // namespace

void Hook(uintptr_t base, uint64_t found) {
    g_base = base;
    g_hooked = 0;
    std::string missing;
    for (int i = 0; i < kSiteCount; ++i) {
        if (found & (1ull << i)) {
            g_hooks[i] = safetyhook::create_mid(reinterpret_cast<void*>(base + kSites[i].rva), kFns[i]);
        }
        if (g_hooks[i]) {
            g_hooked |= 1ull << i;
        } else {
            char one[32];
            snprintf(one, sizeof(one), "%s+0x%X (%d)", missing.empty() ? "" : ", ", kSites[i].rva,
                     kSites[i].pass + 1);
            missing += one;
        }
    }
    int count = 0;
    for (int i = 0; i < kSiteCount; ++i) count += (g_hooked >> i) & 1 ? 1 : 0;
    Log("sync stereo: B13-cut places: %d of %d readers of the camera's cut (%d passes) found and "
        "hooked%s%s",
        count, kSiteCount, kPassCount, missing.empty() ? "" : "; NOT hooked (other bytes): ",
        missing.c_str());
    for (int p = 0; p < kPassCount; ++p) {
        Log("sync stereo: B13-cut pass %d: +0x%X %s", p + 1, kPasses[p].fn, kPasses[p].what);
    }
}

void Unhook() {
    for (auto& h : g_hooks) h = {};
    g_hooked = 0;
}

void Apply(bool there, const std::string& text) {
    const Words w = ParseWords(there, text);
    {
        std::lock_guard lock(g_wordsLock);
        if (g_applied && SameWords(w, g_words)) return;
        g_words = w;
        g_applied = true;
    }
    g_chosen.store(w.passes, std::memory_order_relaxed);
    g_aoFresh.store(w.aoFresh, std::memory_order_relaxed);
    const std::string list = PassesText(w.passes);
    Log("sync stereo: B13-cut words: cut_pass=%s (%s)", list.c_str(),
        !g_hooked                         ? "its places were NOT found: nothing changes"
        : list == "all"                   ? "every reader sees history_cut='s cut, as before"
        : list == "none"                  ? "no hooked reader sees history_cut='s cut"
                                          : "only these passes see history_cut='s cut; the others "
                                            "keep their history");
    bool aoHooked = true;
    for (int i = 0; i < kSiteCount; ++i) {
        if ((kAoPasses & (1ull << kSites[i].pass)) && !(g_hooked & (1ull << i))) aoHooked = false;
    }
    Log("sync stereo: B13-cut words: ao_fresh=%d (%s)", w.aoFresh ? 1 : 0,
        !aoHooked    ? "the SSAO's readers were NOT found: nothing changes"
        : w.aoFresh  ? "the game's SSAO draws without its history while pairs run"
                     : "the game's SSAO keeps its history, as before");
}

void Render(int phase) {
    if (phase) {
        uint32_t counter = 0;
        if (ReadBytes(g_base + kFrameCounter, &counter, sizeof(counter))) {
            g_lastSecond.store(counter, std::memory_order_relaxed);
            g_anySecond.store(true, std::memory_order_relaxed);
        }
    }
    if (!phase) g_own.store(0, std::memory_order_release);
    g_render.store(phase ? 1 : 0, std::memory_order_release);
}

void OwnHistoriesNow(const OwnHistories& own) {
    const uint64_t mask = OwnMask(own);
    g_own.store(mask, std::memory_order_release);
    // One line at each change (the fog's is decided in its pass: named with it).
    if (g_ownLogged.exchange(mask, std::memory_order_relaxed) != mask) {
        Log("sync stereo: B13-cut own histories: the right render's own %s (FSR twin %d, TAA %d, "
            "SSAO %d; the fog's when fog_history=1 swaps its textures in: pass 11): these readers "
            "never see our cut, whatever cut_pass= says (their history is not shared, a cut would "
            "only throw it away)",
            OwnText(mask).c_str(), own.fsr ? 1 : 0, own.taa ? 1 : 0, own.screenEffect ? 1 : 0);
    }
}

void SetFogOwnQuery(bool (*fogOwnNow)()) {
    g_fogOwnNow.store(fogOwnNow, std::memory_order_release);
}

void NoteOwnCut(int phase, int32_t gameWord, uint32_t counter) {
    const int i = phase ? 1 : 0;
    if (gameWord != 0) {
        g_ownAt[i].store(kNone, std::memory_order_release);
        g_n.gameCuts.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    g_ownAt[i].store(counter, std::memory_order_release);
    g_n.notes.fetch_add(1, std::memory_order_relaxed);
}

void Log10s() {
    const unsigned long long notes = Take(g_n.notes);
    const unsigned long long gameCuts = Take(g_n.gameCuts);
    const uint64_t chosen = g_chosen.load(std::memory_order_relaxed);
    std::string reached;
    unsigned long long seenAll = 0, hiddenAll = 0, forcedAll = 0, keptAll = 0;
    std::string kept;
    for (int p = 0; p < kPassCount; ++p) {
        const unsigned long long seen = Take(g_n.seen[p]);
        const unsigned long long hidden = Take(g_n.hidden[p]);
        const unsigned long long keptHere = Take(g_n.kept[p]);
        keptAll += keptHere;
        if (keptHere) {
            char k[32];
            snprintf(k, sizeof(k), " %d:%llu", p + 1, keptHere);
            kept += k;
        }
        forcedAll += Take(g_n.forced[p]);
        seenAll += seen;
        hiddenAll += hidden;
        if (!seen && !hidden) continue;
        char one[48];
        snprintf(one, sizeof(one), " %d:%llu%s", p + 1, seen + hidden, hidden ? "h" : "");
        reached += one;
    }
    const bool aoFresh = g_aoFresh.load(std::memory_order_relaxed);
    if (!notes && !gameCuts && chosen == kAllPasses && !aoFresh) return;
    Log("sync stereo: B13-cut 10 s: cut_pass=%s: %llu renders with our cut (%llu where the game "
        "had its own: nothing hidden); reads %llu seen, %llu hidden; passes reached (reads, h "
        "hidden):%s; ao_fresh=%d: %llu SSAO reads given a cut; own histories kept (reads hidden "
        "because the right eye's history there is its own): %llu%s",
        PassesText(chosen).c_str(), notes, gameCuts, seenAll, hiddenAll,
        reached.empty() ? " none" : reached.c_str(), aoFresh ? 1 : 0, forcedAll, keptAll,
        kept.empty() ? "" : (" (" + kept.substr(1) + ")").c_str());
}

}  // namespace tsv::syncstereo::passcut
