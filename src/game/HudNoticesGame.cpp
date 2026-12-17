#include "game/HudNoticesGame.h"
#include "core/PerfHook.h"  // perf/game-thread

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "game/HeapWatchGame.h"

namespace tsv::hudnotice {
namespace {

// [static, build v1053.9.1110.1020; HudNotices.h, docs/ITEMS-AND-INVENTORY.md 5.4]
// In ENQUEUE +0x6E5EF0: call +0x6EFAC0 (the letterbox); test rax, rax; je +0x6E5FEF (none: not
// shown); mov rdx, rbx (the message); mov rcx, rax (the letterbox); call +0x6E6000 (the insert,
// its only caller); then +0x6E5FEF: add rsp, 20h; pop rbx; ret.
constexpr uint32_t kSiteCheck = 0x6E5FDA;
constexpr uint8_t kSiteBytes[] = {0xE8, 0xE1, 0x9A, 0x00, 0x00, 0x48, 0x85, 0xC0, 0x74, 0x0B, 0x48,
                                  0x8B, 0xD3, 0x48, 0x8B, 0xC8, 0xE8, 0x11, 0x00, 0x00, 0x00};
constexpr uint32_t kHookAt = 0x6E5FE4;   // mov rdx, rbx: rbx the message, rax its letterbox
constexpr uint32_t kSkipTo = 0x6E5FEF;   // past the insert: the game's own "no letterbox" way
// ENQUEUE's frame at the hook: push rbx, sub rsp 20h: its return at rsp+0x28.
constexpr uintptr_t kEnqueueReturn = 0x28;
// CreateMessage +0x6E6490(kind, layout, data, arg) calls ENQUEUE and returns to +0x6E6541; its
// frame (push r14, sub rsp 30h) puts its own return at rsp+0x68 from the hook.
constexpr uint32_t kCreateMessageReturn = 0x6E6541;
constexpr uintptr_t kCreateMessageCaller = 0x68;
// The message: +0x30 the kind, +0x38 the layout's hash (CreateMessage's rdx), +0x54 its own
// letterbox override (-1 none).
constexpr uintptr_t kMessageKind = 0x30, kMessageLayout = 0x38, kMessageOverride = 0x54;
// The UI manager's letterboxes (GameMenu.h reminder): +0x3B8 + id*0x18.
constexpr uintptr_t kManager = 0x348F7E0, kSlots = 0x3B8, kSlotSize = 0x18;
constexpr int kLetterboxes = 20;

const char* LetterboxName(int id) {
    static const char* const kNames[kLetterboxes] = {
        "Alert", "DestinationReentry", "LegendsDefend", "Log", "Loot", "MagatamaTicker",
        "MenuTrainer", "ObjectiveExtra", "PolycutInfo", "PolycutTitle", "Popover",
        "ScreenHighlight", "TeamfightCurse", "LegendsProgress", "HudSymbol", "MissionStart",
        "Primary", "Objective", "Secondary", "Trainer"};
    return id >= 0 && id < kLetterboxes ? kNames[id] : "?";
}

uintptr_t g_base = 0;
uintptr_t g_textBegin = 0, g_textEnd = 0;
SafetyHookMid g_hook;
std::once_flag g_installOnce;
std::atomic<int> g_mode{static_cast<int>(Mode::Stamp)};
std::atomic<uint64_t> g_bits0{0}, g_bits1{0};
std::atomic<int> g_lastKind{-1};
std::atomic<uint64_t> g_lastTick{0};
std::atomic<bool> g_lastStamped{false};
std::atomic<unsigned> g_stamped{0};
std::atomic<uint64_t> g_lastStampTick{0};
std::atomic<uint64_t> g_regionTick{0};  // a place's name last shown
std::atomic<int> g_perKind[kKinds] = {};
std::atomic<int> g_lines{0};
std::mutex g_logLock;

template <typename T>
bool ReadValue(uintptr_t address, T* out) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), sizeof(T));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Same(uintptr_t address, const uint8_t* bytes, size_t size) {
    __try {
        return std::memcmp(reinterpret_cast<const void*>(address), bytes, size) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

uint32_t Rva(uintptr_t address) {
    return address > g_base && address - g_base < 0x80000000ull ? static_cast<uint32_t>(address - g_base) : 0;
}

// A return address into the exe's code: a call just before it (E8 rel32, FF 15, FF /2 forms).
bool LooksLikeReturn(uintptr_t v) {
    if (v < g_textBegin + 8 || v >= g_textEnd) return false;
    uint8_t b[8] = {};
    if (!ReadValue(v - 8, &b)) return false;
    return b[3] == 0xE8 || (b[2] == 0xFF && (b[3] & 0x38) == 0x10) ||
           (b[5] == 0xFF && (b[6] & 0x38) == 0x10) || (b[6] == 0xFF && (b[7] & 0xF8) == 0xD0);
}

void FindText() {
    __try {
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(g_base);
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(g_base + dos->e_lfanew);
        const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
        for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++s) {
            if (s->Characteristics & IMAGE_SCN_MEM_EXECUTE) {
                g_textBegin = g_base + s->VirtualAddress;
                g_textEnd = g_textBegin + s->Misc.VirtualSize;
                return;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

int LetterboxOf(uintptr_t box) {
    for (int id = 0; id < kLetterboxes; ++id) {
        uintptr_t p = 0;
        if (ReadValue(g_base + kManager + kSlots + static_cast<uintptr_t>(id) * kSlotSize, &p) && p == box) {
            return id;
        }
    }
    return -1;
}

Kinds CurrentKinds() {
    Kinds k;
    k.bits[0] = g_bits0.load(std::memory_order_relaxed);
    k.bits[1] = g_bits1.load(std::memory_order_relaxed);
    return k;
}

// The thread that shows the message (a script's native, the HUD's update), just before the
// insert: rbx the message, rax its letterbox.
void OnInsert(SafetyHookContext& ctx) {
    const uintptr_t message = static_cast<uintptr_t>(ctx.rbx);
    int32_t kind = -1;
    if (!ReadValue(message + kMessageKind, &kind)) return;
    const auto mode = static_cast<Mode>(g_mode.load(std::memory_order_relaxed));
    const Verdict v = Decide(mode, CurrentKinds(), kind);
    const uint64_t now = GetTickCount64();
    if (v == Verdict::Stamp) {
        ctx.rip = g_base + kSkipTo;  // the game's own "no letterbox": never shown
        g_stamped.fetch_add(1, std::memory_order_relaxed);
        g_lastStampTick.store(now, std::memory_order_relaxed);
    }
    if (v != Verdict::Stamp && RegionKind(kind)) g_regionTick.store(now, std::memory_order_relaxed);
    g_lastKind.store(kind, std::memory_order_relaxed);
    g_lastStamped.store(v == Verdict::Stamp, std::memory_order_relaxed);
    g_lastTick.store(now, std::memory_order_relaxed);

    // The log: the first few of each kind in full, then counted (never wait on this thread).
    const bool known = kind >= 0 && kind < kKinds;
    const int seen = known ? g_perKind[kind].fetch_add(1, std::memory_order_relaxed) + 1 : 0;
    if (known && seen > kLinesPerKind) return;
    if (g_lines.load(std::memory_order_relaxed) >= kMostLines) return;
    std::unique_lock lock(g_logLock, std::try_to_lock);
    if (!lock.owns_lock()) return;
    g_lines.fetch_add(1, std::memory_order_relaxed);
    uintptr_t ret0 = 0, ret1 = 0;
    ReadValue(static_cast<uintptr_t>(ctx.rsp) + kEnqueueReturn, &ret0);
    if (Rva(ret0) == kCreateMessageReturn) ReadValue(static_cast<uintptr_t>(ctx.rsp) + kCreateMessageCaller, &ret1);
    // Up to three more of the stack's return addresses: the script native or the HUD's caller.
    uint32_t more[3] = {};
    int found = 0;
    for (uintptr_t off = kEnqueueReturn + 8; off < 0x300 && found < 3; off += 8) {
        if (off == kCreateMessageCaller && ret1) continue;
        uintptr_t v2 = 0;
        if (!ReadValue(static_cast<uintptr_t>(ctx.rsp) + off, &v2) || !LooksLikeReturn(v2)) continue;
        more[found++] = Rva(v2);
    }
    uint64_t layout = 0;
    int32_t own = -1;
    ReadValue(message + kMessageLayout, &layout);
    ReadValue(message + kMessageOverride, &own);
    const int box = LetterboxOf(static_cast<uintptr_t>(ctx.rax));
    const char* what = v == Verdict::Stamp        ? "STAMPED OUT at the source (not shown, the script goes on; "
                       : v == Verdict::WouldStamp ? "probe: stamp would take it off"
                                                  : "shown (the game's)";
    char count[48] = "";
    if (v == Verdict::Stamp) {
        tsv::heapwatch::Event("hud: a notice stamped out");
        std::snprintf(count, sizeof(count), "%u stamped so far)", g_stamped.load(std::memory_order_relaxed));
    }
    Log("hud notice: kind %d %s (%s) into letterbox %d %s%s: %s%s; message %p, layout %016llX; "
        "from +0x%X%s (+0x%X) [stack +0x%X +0x%X +0x%X]%s",
        kind, KindName(kind), GroupName(GroupOf(kind)), box, LetterboxName(box),
        own >= 0 ? " (its own override)" : "", what, count, reinterpret_cast<void*>(message),
        static_cast<unsigned long long>(layout), Rva(ret0),
        ret1 ? " via CreateMessage" : "", Rva(ret1), more[0], more[1], more[2],
        known && seen == kLinesPerKind ? " (more of this kind counted, not logged)" : "");
}

void Install() {
    g_base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    if (!g_base) return;
    FindText();
    const bool same = Same(g_base + kSiteCheck, kSiteBytes, sizeof(kSiteBytes));
    if (same) g_hook = safetyhook::create_mid(reinterpret_cast<void*>(g_base + kHookAt), TSV_PERF_MID(OnInsert, "HudNoticesGame: OnInsert"));
    if (g_hook) {
        Log("hud notice: the HUD's message insert hooked (+0x%X, in ENQUEUE +0x6E5EF0): every message "
            "the game shows is logged with its kind; the stamped kinds never reach a letterbox",
            kHookAt);
    } else {
        Log("hud notice: the HUD's message insert NOT hooked (%s, +0x%X): the game's item and tutorial "
            "notices still come; the item banner's card handling and prompt_stop.txt stay the fallback",
            same ? "the hook failed" : "other bytes", kHookAt);
    }
}

}  // namespace

void Apply(Mode mode, const Kinds& kinds) {
    std::call_once(g_installOnce, Install);
    const int before = g_mode.exchange(static_cast<int>(mode), std::memory_order_relaxed);
    const uint64_t b0 = g_bits0.exchange(kinds.bits[0], std::memory_order_relaxed);
    const uint64_t b1 = g_bits1.exchange(kinds.bits[1], std::memory_order_relaxed);
    static std::atomic<bool> logged{false};
    if (logged.exchange(true) && before == static_cast<int>(mode) && b0 == kinds.bits[0] &&
        b1 == kinds.bits[1]) {
        return;
    }
    std::string list;
    for (int k = 0; k < kKinds; ++k) {
        if (!kinds.Has(k)) continue;
        if (!list.empty()) list += ", ";
        list += std::to_string(k) + " " + KindName(k);
    }
    Log("hud notice: notices %s (items.txt): %s; %d kind(s): %s%s", ModeName(mode),
        mode == Mode::Stamp   ? "the game's item, unlock and tutorial notices, STANDOFF and the button hints never reach the HUD"
        : mode == Mode::Probe ? "logged only"
                              : "the game's own notices",
        kinds.Count(), list.empty() ? "none" : list.c_str(),
        g_hook ? "" : " (NOT in effect: the insert is not hooked)");
}

bool Hooked() { return static_cast<bool>(g_hook); }

Last LastSeen() {
    Last l;
    l.kind = g_lastKind.load(std::memory_order_relaxed);
    l.tick = g_lastTick.load(std::memory_order_relaxed);
    l.stamped = g_lastStamped.load(std::memory_order_relaxed);
    return l;
}

unsigned StampedSoFar() { return g_stamped.load(std::memory_order_relaxed); }

bool RegionNameUp() { return RegionUp(g_regionTick.load(std::memory_order_relaxed), GetTickCount64()); }

uint64_t LastStampTick() { return g_lastStampTick.load(std::memory_order_relaxed); }

}  // namespace tsv::hudnotice
