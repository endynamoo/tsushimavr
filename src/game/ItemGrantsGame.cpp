#include "game/ItemGrantsGame.h"
#include "core/PerfHook.h"  // perf/game-thread

#include <windows.h>

#include <atomic>
#include <cstring>
#include <mutex>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "game/GameInventory.h"
#include "game/HeapWatchGame.h"
#include "core/SwitchFiles.h"
#include "game/HudNoticesGame.h"

namespace tsv::itemgrants {
namespace {

// [static, build v1053.9.1110.1020; docs/ITEMS-AND-INVENTORY.md 5.3]
// SetGearAcquired +0x52D5D0(inventory, kind, acquired, flag): mov [rsp+8], rbx; mov [rsp+10h],
// rsi; mov [rsp+18h], rdi; push rbp; push r12; push r13; push r14; push r15; lea rbp,
// [rsp-37h]; sub rsp, 0C0h; mov rbx, rcx; movzx r13d, r9b (then the Legends-bank test).
constexpr uint32_t kSetGearAcquired = 0x52D5D0;
constexpr uint8_t kEntryBytes[] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x48, 0x89, 0x7C, 0x24, 0x18,
    0x55, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0x6C, 0x24, 0xC9, 0x48,
    0x81, 0xEC, 0xC0, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xD9, 0x45, 0x0F, 0xB6, 0xE9};
// Its only caller's return: the task graph's property pass (+0x6C8B90) giving a task's gear.
constexpr uint32_t kTaskPassReturn = 0x6C9E5B;
// The inventory's acquired byte per kind, in the story bank and the Legends bank.
constexpr uintptr_t kAcquiredStory = 0xE70 + 0x64;
constexpr uintptr_t kAcquiredLegends = 0x3160 + 0x64;
// The kinds' names, the exe's own (pointers, as GearGame.cpp).
constexpr uintptr_t kGearKindNames = 0x17C07F0;
// Lines logged at most (a grant is rare: a new game's prologue gives a few dozen).
constexpr unsigned kMostLines = 400;

// [static, build v1053.9.1110.1020; docs/VR-INVENTORY-RESEARCH.md 1.3, 1.4] The slot table's
// setter +0x52D770(inventory, slot, kind): what Jin wears in each of the 25 slots, written by
// Equip +0x8DDD00 (scripts' ENSURE_GEAR_EQUIPPED, the tester loadout, the spirit start's gifts)
// with no SetGearAcquired at all (the GearReceived notices of 2026-12-14 09:25). Hooked at its
// entry, followed by GameInventory.h FollowSetter (the banks and the save-slot test from its own
// code); a blocked write gets the kind the slot already holds, so the setter's own compare
// returns: no write, no save change.
uint32_t g_slotSetter = 0;
int32_t g_bankYes = 0, g_bankNo = 0;
uint32_t g_slotByte = 0;
uint8_t g_yesValue = 0;
SafetyHookMid g_slotHook;
std::atomic<unsigned> g_slotBlocked{0};

uintptr_t g_base = 0;
SafetyHookMid g_hook;
std::atomic<int> g_mode{static_cast<int>(Mode::Block)};
std::atomic<unsigned> g_blocked{0};
std::atomic<int> g_lastKind{-1};
std::atomic<unsigned> g_lines{0};
std::once_flag g_installOnce;
std::mutex g_logLock;
thread_local int t_own = 0;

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

struct NameBuf {
    char text[40];
};

NameBuf KindName(int kind) {
    NameBuf b{};
    uintptr_t p = 0;
    if (kind < 0 || kind >= kGearKinds ||
        !ReadValue(g_base + kGearKindNames + 8 * static_cast<uintptr_t>(kind), &p) || !ReadValue(p, &b)) {
        std::strcpy(b.text, "?");
        return b;
    }
    b.text[sizeof(b.text) - 1] = 0;
    for (char c : b.text) {
        if (!c) break;
        if (c < 32 || c > 126) {
            std::strcpy(b.text, "?");
            break;
        }
    }
    return b;
}

uint32_t Rva(uintptr_t address) {
    return address > g_base && address - g_base < 0x80000000ull ? static_cast<uint32_t>(address - g_base) : 0;
}

// The game's thread (a task's state change), at SetGearAcquired's entry: rcx = the inventory,
// edx = the gear kind, r8b = the new acquired value, r9b = the flag, [rsp] = the caller.
void OnSetGearAcquired(SafetyHookContext& ctx) {
    const auto mode = static_cast<Mode>(g_mode.load(std::memory_order_relaxed));
    if (mode == Mode::Allow) return;
    Grant g;
    g.kind = static_cast<int32_t>(ctx.rdx);
    g.acquire = static_cast<uint8_t>(ctx.r8) != 0;
    g.ours = t_own > 0;
    const uintptr_t inv = static_cast<uintptr_t>(ctx.rcx);
    if (g.kind >= 0 && g.kind < kGearKinds) {
        uint8_t story = 0, legends = 0;
        ReadValue(inv + kAcquiredStory + static_cast<uintptr_t>(g.kind), &story);
        ReadValue(inv + kAcquiredLegends + static_cast<uintptr_t>(g.kind), &legends);
        g.ownedNow = story != 0 || legends != 0;
    }
    const Verdict v = Decide(mode, g);
    if (v == Verdict::Block) {
        // The value the byte already has: the function's own compare returns at once, with no
        // write, no save change and no event (the "new item" notice).
        ctx.r8 = ctx.r8 & ~0xFFull;
        g_blocked.fetch_add(1, std::memory_order_relaxed);
        tsv::heapwatch::Event("items: a grant blocked");
        g_lastKind.store(g.kind, std::memory_order_relaxed);
    }
    if (!g.acquire && v == Verdict::Pass && !g.ours) return;  // a take-away: not logged
    if (g_lines.load(std::memory_order_relaxed) >= kMostLines) return;
    std::unique_lock lock(g_logLock, std::try_to_lock);
    if (!lock.owns_lock()) return;  // never wait on the game's thread
    g_lines.fetch_add(1, std::memory_order_relaxed);
    uintptr_t ret = 0;
    ReadValue(static_cast<uintptr_t>(ctx.rsp), &ret);
    const uint32_t from = Rva(ret);
    const char* source = from == kTaskPassReturn ? "a task's gear grant" : "another caller";
    const NameBuf name = KindName(g.kind);
    const char* group = GroupName(GroupOf(g.kind));
    if (v == Verdict::Block) {
        Log("items: the game's grant of %s (gear kind %d, %s) blocked (%s +0x%X, flag %u): not in the "
            "inventory, no notice; %u blocked so far",
            name.text, g.kind, group, source, from, static_cast<unsigned>(static_cast<uint8_t>(ctx.r9)),
            g_blocked.load(std::memory_order_relaxed));
    } else if (v == Verdict::WouldBlock) {
        Log("items: probe: the game grants %s (gear kind %d, %s; %s +0x%X): block would stop it", name.text,
            g.kind, group, source, from);
    } else {
        Log("items: the game's grant of %s (gear kind %d, %s) passed (%s; %s +0x%X)", name.text, g.kind, group,
            g.ours         ? "the mod's own"
            : g.ownedNow   ? "Jin has it already"
            : g.acquire    ? (mode == Mode::Probe ? "probe" : "a weapon, tool or ability stays the game's")
                           : "taken away",
            source, from);
    }
}

// The game's thread, at the slot setter's entry: rcx = the inventory, edx = the slot, r8d = the
// gear kind (-1: emptied), [rsp] = the caller. The same verdict as a grant (ItemGrants.h Decide):
// a worn piece, charm or horse gear the inventory has not acquired does not go into the slot
// table. An emptying always passes, and so does the chest when its slot is empty (the body
// needs one after a load: the slot walker +0x8E20F0 dresses Jin from this table).
void OnSlotWrite(SafetyHookContext& ctx) {
    const auto mode = static_cast<Mode>(g_mode.load(std::memory_order_relaxed));
    if (mode == Mode::Allow) return;
    const int slot = static_cast<int32_t>(ctx.rdx);
    const int kind = static_cast<int32_t>(ctx.r8);
    if (kind < 0 || kind >= kGearKinds || slot < 0 || slot >= gameinv::kGearSlots) return;
    const uintptr_t inv = static_cast<uintptr_t>(ctx.rcx);
    Grant g;
    g.kind = kind;
    g.acquire = true;
    g.ours = t_own > 0;
    uint8_t story = 0, legends = 0, which = 0;
    ReadValue(inv + kAcquiredStory + static_cast<uintptr_t>(kind), &story);
    ReadValue(inv + kAcquiredLegends + static_cast<uintptr_t>(kind), &legends);
    g.ownedNow = story != 0 || legends != 0;
    const bool whichRead = ReadValue(g_base + g_slotByte, &which);
    const uintptr_t bank = inv + static_cast<uintptr_t>(which == g_yesValue ? g_bankYes : g_bankNo);
    int32_t current = -1;
    const bool currentRead = whichRead && ReadValue(bank + 4 * static_cast<uintptr_t>(slot), &current);
    if (!currentRead || current == kind) return;
    Verdict v = Decide(mode, g);
    bool keptBody = false;  // ArmorChest empty: the body keeps the game's piece
    if (v != Verdict::Pass && slot == 3 && current < 0) {
        v = Verdict::Pass;
        keptBody = true;
    }
    if (v == Verdict::Pass && !keptBody) return;
    if (v == Verdict::Block) {
        ctx.r8 = (ctx.r8 & ~0xFFFFFFFFull) | static_cast<uint32_t>(current);
        g_slotBlocked.fetch_add(1, std::memory_order_relaxed);
        g_blocked.fetch_add(1, std::memory_order_relaxed);
        g_lastKind.store(kind, std::memory_order_relaxed);
        tsv::heapwatch::Event("items: a slot write blocked");
    }
    if (g_lines.load(std::memory_order_relaxed) >= kMostLines) return;
    std::unique_lock lock(g_logLock, std::try_to_lock);
    if (!lock.owns_lock()) return;  // never wait on the game's thread
    g_lines.fetch_add(1, std::memory_order_relaxed);
    uintptr_t ret = 0;
    ReadValue(static_cast<uintptr_t>(ctx.rsp), &ret);
    const NameBuf name = KindName(kind);
    const NameBuf was = KindName(current);
    if (v == Verdict::Block) {
        Log("items: the game's equip of %s (gear kind %d, %s, never acquired) into slot %d %s BLOCKED at the slot "
            "table (caller +0x%X): the slot keeps %s (%d); %u slot writes blocked so far",
            name.text, kind, GroupName(GroupOf(kind)), slot, gameinv::SlotName(slot), Rva(ret),
            current >= 0 ? was.text : "nothing", current, g_slotBlocked.load(std::memory_order_relaxed));
    } else if (v == Verdict::WouldBlock) {
        Log("items: probe: the game equips %s (gear kind %d, %s, never acquired) into slot %d %s (caller +0x%X): "
            "block would stop it at the slot table",
            name.text, kind, GroupName(GroupOf(kind)), slot, gameinv::SlotName(slot), Rva(ret));
    } else {
        Log("items: the game's equip of %s (gear kind %d, never acquired) into the empty chest slot passed (caller "
            "+0x%X): the body keeps a chest piece after a load",
            name.text, kind, Rva(ret));
    }
}

// The slot setter followed from its own code (in the image, guarded).
void InstallSlotHook() {
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(g_base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(g_base + dos->e_lfanew);
    const uint32_t imageSize = nt->OptionalHeader.SizeOfImage;
    const auto fetch = [&](uint32_t rva, size_t size) -> const uint8_t* {
        if (static_cast<uint64_t>(rva) + size > imageSize) return nullptr;
        return Same(g_base + rva, reinterpret_cast<const uint8_t*>(g_base + rva), 1)
                   ? reinterpret_cast<const uint8_t*>(g_base + rva)
                   : nullptr;
    };
    gameinv::Setter setter;
    const uint8_t* test = nullptr;
    if (gameinv::FollowSetter(gameinv::kSlotSetter, fetch, setter) && setter.field == 0) {
        test = fetch(setter.test, gadgetcounts::kSlotTestSize);
    }
    if (!test || !gadgetcounts::Matches(test, gadgetcounts::kSlotTestPattern, gadgetcounts::kSlotTestSize)) {
        Log("items: the game's slot table NOT hooked (the slot setter +0x%X has other bytes): equips that skip the "
            "grant still reach the inventory",
            gameinv::kSlotSetter);
        return;
    }
    g_slotSetter = setter.rva;
    g_bankYes = setter.bankYes;
    g_bankNo = setter.bankNo;
    g_slotByte = gadgetcounts::Target(setter.test, test, 2, 7);
    g_yesValue = test[6];
    g_slotHook = safetyhook::create_mid(reinterpret_cast<void*>(g_base + g_slotSetter), TSV_PERF_MID(OnSlotWrite, "ItemGrantsGame: OnSlotWrite"));
    Log("items: the game's slot table %s (the slot setter +0x%X; banks +0x%X / +0x%X by the byte +0x%X == %u): an "
        "equip of a piece never acquired is blocked there too",
        g_slotHook ? "hooked" : "NOT hooked (the hook failed)", g_slotSetter, static_cast<unsigned>(g_bankYes),
        static_cast<unsigned>(g_bankNo), g_slotByte, static_cast<unsigned>(g_yesValue));
}

void Install() {
    g_base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    if (g_base) InstallSlotHook();
    if (g_base && Same(g_base + kSetGearAcquired, kEntryBytes, sizeof(kEntryBytes))) {
        g_hook = safetyhook::create_mid(reinterpret_cast<void*>(g_base + kSetGearAcquired), TSV_PERF_MID(OnSetGearAcquired, "ItemGrantsGame: OnSetGearAcquired"));
    }
    if (g_hook) {
        Log("items: the game's gear grant hooked (SetGearAcquired +0x%X)", kSetGearAcquired);
    } else {
        Log("items: the game's gear grant NOT hooked (%s, +0x%X): the game's items still come; the item "
            "banner and the card handling stay the fallback",
            g_base && Same(g_base + kSetGearAcquired, kEntryBytes, sizeof(kEntryBytes)) ? "the hook failed"
                                                                                       : "other bytes",
            kSetGearAcquired);
    }
}

}  // namespace

void ReadSwitch(const std::wstring& dir) {
    bool there = false;
    const std::string text = switches::SwitchText(dir, L"items.txt", &there);
    const Config c = Parse(text);
    const int before = g_mode.exchange(static_cast<int>(c.mode), std::memory_order_relaxed);
    std::call_once(g_installOnce, Install);
    // The game's item, unlock and tutorial notices on the HUD (HudNotices.h): the other half of
    // the stamp, for what comes without a gear grant (ammo, techniques, tutorials, dyes).
    hudnotice::Apply(c.notices, c.kinds);
    static std::atomic<bool> logged{false};
    if (!logged.exchange(true) || before != static_cast<int>(c.mode)) {
        const char* what = c.mode == Mode::Block      ? "the game's helmets, masks, charms, armour and horse gear "
                                                        "never reach the inventory (weapons, tools and "
                                                        "abilities stay the game's)"
                           : c.mode == Mode::BlockAll ? "no gear of the game's reaches the inventory"
                           : c.mode == Mode::Allow    ? "the game's own grants"
                                                      : "the game's grants logged only";
        Log("items: grants %s (items.txt%s): %s%s%s", ModeName(c.mode), there ? "" : " not there: the default",
            what, c.unknown ? "; words not understood in it (grants block|blockall|allow|probe, notices stamp|keep|probe, "
                                       "stamp <kind>, show <kind>)" : "",
            g_hook ? "" : " (NOT in effect: the grant is not hooked)");
    }
}

bool Hooked() { return static_cast<bool>(g_hook); }

bool SlotTableHooked() { return static_cast<bool>(g_slotHook); }

unsigned SlotWritesBlocked() { return g_slotBlocked.load(std::memory_order_relaxed); }

unsigned BlockedSoFar() { return g_blocked.load(std::memory_order_relaxed); }

int LastBlockedKind() { return g_lastKind.load(std::memory_order_relaxed); }

OwnGrant::OwnGrant() { ++t_own; }
OwnGrant::~OwnGrant() { --t_own; }

}  // namespace tsv::itemgrants
