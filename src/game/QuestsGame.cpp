#include "game/QuestsGame.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <vector>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "feature/Feature.h"
#include "game/GameMenu.h"
#include "game/GameMenuGame.h"
#include "game/ModSaveGame.h"
#include "game/OccupationGame.h"
#include "game/Territory.h"
#include "game/TerritoryGame.h"
#include "xr/DebugPanelLayer.h"

namespace tsv::quests {
namespace {

constexpr const wchar_t* kSwitch = L"quests.txt";
constexpr const char* kTag = "quests";

// --- The game's (static, build v1053.9.1110.1020; docs/QUEST-ACTS-RESEARCH.md 2) ---------------

// Find(dict, tbid) +0x4F1C50: for each loaded language package, a bsearch over its sorted rows
// {int64 tbid, const char* utf8}; the row or 0. Its first 40 bytes: the prologue (mov [rsp+8],
// rbx; mov [rsp+10h], rbp; mov [rsp+18h], rsi; push rdi; sub rsp, 40h), then the same bytes
// GameMenuGame.cpp checks at +0x4F1C64 (mov rsi, rdx; cmp rdx, -1; je; mov rbx, [rcx]; ...).
constexpr uintptr_t kFind = 0x4F1C50;
constexpr uint8_t kFindCode[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24,
                                 0x18, 0x57, 0x48, 0x83, 0xEC, 0x40, 0x48, 0x8B, 0xF2, 0x48, 0x83, 0xFA, 0xFF, 0x74,
                                 0x5C, 0x48, 0x8B, 0x19, 0x48, 0x63, 0x41, 0x08, 0x48, 0x8D, 0x3C, 0xC3};
// The class registry: the game object +0x1ED1FD0; class `id`'s first live object at
// game + 0x194C8 + id*0x10 (+0x85F2A0: movsxd rax, edx; shl rax, 4; add rax, 0x194C8; add rax,
// rcx; ret), each object's next at +0x70 (OccupationGame.cpp, proven for CHeroDestination).
constexpr uintptr_t kGame = 0x1ED1FD0, kRegistry = 0x194C8, kNext = 0x70;
constexpr uintptr_t kSlotFn = 0x85F2A0;
constexpr uint8_t kSlotCode[] = {0x48, 0x63, 0xC2, 0x48, 0xC1, 0xE0, 0x04, 0x48, 0x05,
                                 0xC8, 0x94, 0x01, 0x00, 0x48, 0x03, 0xC1, 0xC3};
// The HUD's queue Enqueue(queue, item) +0x6E6000 (its one caller: +0x6E5EF0, which every banner,
// notice and objective line goes through; docs/QUESTS-GAME-UI-RESEARCH.md 1). The item: its kind
// at +0x30 (kMessageKinds), its text id at +0x38. Its first 16 bytes: mov rax, rsp; push r13;
// push r14; sub rsp, 58h; cmp qword [rdx+48h], 0.
constexpr uintptr_t kEnqueue = 0x6E6000;
constexpr uint8_t kEnqueueCode[] = {0x48, 0x8B, 0xC4, 0x41, 0x55, 0x41, 0x56, 0x48,
                                    0x83, 0xEC, 0x58, 0x48, 0x83, 0x7A, 0x48, 0x00};
constexpr uintptr_t kItemKind = 0x30, kItemText = 0x38;
// The followed (tracked) tale: the task graph +0x33C9CF0 + 0x108, a mission's display record (its
// kind +0x40, title text id +0x48, display flags +0x60, task index +0xA). Checked through the
// script's IS_FOLLOWED +0xBF7A40 (cmp [rip+27D23A8h], rax).
constexpr uintptr_t kFollowedMission = 0x33C9DF8;
constexpr uintptr_t kFollowedCheckAt = 0xBF7A40;
constexpr uint8_t kFollowedCheck[] = {0x48, 0x8B, 0x41, 0x28, 0x48, 0x85, 0xC0, 0x74,
                                      0x0C, 0x48, 0x39, 0x05, 0xA8, 0x23, 0x7D, 0x02};
// The followed waypoints and destinations (what the guiding wind and the map's tracked marks
// follow): pointer array +0x180F4E0, count +0x180F4E8. Checked through the unfollow +0x9650F0.
constexpr uintptr_t kFollowedList = 0x180F4E0, kFollowedCount = 0x180F4E8;
constexpr uintptr_t kFollowedListCheckAt = 0x9650F0;
constexpr uint8_t kFollowedListCheck[] = {0x48, 0x63, 0x05, 0xF1, 0xA3, 0xEA, 0x00, 0x45,
                                          0x33, 0xC9, 0x4C, 0x8B, 0x05, 0xDF, 0xA3, 0xEA};
constexpr int kMostFollowed = 8;

// banner (docs/QUESTS-GAME-UI-RESEARCH.md 1): PostMessage(kind, tbid, dict, param) +0x6EF210 makes a
// 0x60-byte HUD item (refcount +0x8, from 0) and hands it to +0x6E5EF0, which refuses a kind above
// 0x52 and enqueues the rest; it returns the item. The game's callers (+0x90619B, the Alert) pass
// a null dictionary and -1, take a reference and keep the item until their next one, dropping the
// old with `add [rcx+8], -1; jne; call +0x7E0560` (the release: the item's virtual destructor).
// Checked: PostMessage's first 40 bytes (through mov ecx, 60h; mov rdi, r8; mov r14, rdx),
// +0x6E5EF0's cmp edx, 52h; ja, and the release's 17 bytes.
constexpr uintptr_t kPostMessage = 0x6EF210;
constexpr uint8_t kPostMessageCode[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24,
                                        0x18, 0x48, 0x89, 0x7C, 0x24, 0x20, 0x41, 0x56, 0x48, 0x83, 0xEC, 0x30, 0x8B, 0xF1,
                                        0x41, 0x8B, 0xE9, 0xB9, 0x60, 0x00, 0x00, 0x00, 0x49, 0x8B, 0xF8, 0x4C};
constexpr uintptr_t kSetKind = 0x6E5EF0;
constexpr uint8_t kSetKindCode[] = {0x83, 0xFA, 0x52, 0x0F, 0x87, 0xFB, 0x00, 0x00, 0x00};
constexpr uintptr_t kRelease = 0x7E0560;
constexpr uint8_t kReleaseCode[] = {0x48, 0x85, 0xC9, 0x74, 0x0C, 0x48, 0x8B, 0x01, 0xBA,
                                    0x01, 0x00, 0x00, 0x00, 0x48, 0xFF, 0x60, 0x10};
constexpr uintptr_t kItemRefs = 0x8;

// pin (docs/QUESTS-GAME-UI-RESEARCH.md 3a): the CHeroDestination's OWN SetFollowed(dest, bool)
// +0x9665A0 (QuestBook.h kPinDestFollowByte: the crash of 2026-12-16 came from calling the
// waypoint's setter +0x96E760 on a destination). It sets the byte dest+0x220, takes the
// destination out of or puts it into the followed list (+0x180F4E0), then calls the waypoint's
// setter +0x96E760 on its own waypoint (dest+0x228; the world map's "track" +0xBC783C sets only
// that one). The game calls it so on a mission's end (+0x9635A5) and on a load (+0x8B2CBE).
// Checked: its first 27 bytes (through movzx eax, byte [rcx+220h]; movzx edi, dl; mov rbx, rcx;
// cmp al, dl; je), the destination's vtable +0x121CC10 slot +0x108 = +0x962D20, and that one's
// jmp to +0x9665A0 at +0x962D45. Each call checks the object first (QuestBook.h GuardPinTarget).
constexpr uintptr_t kDestSetFollowed = 0x9665A0;
constexpr uint8_t kDestSetFollowedCode[] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC,
                                            0x20, 0x0F, 0xB6, 0x81, 0x20, 0x02, 0x00, 0x00, 0x0F,
                                            0xB6, 0xFA, 0x48, 0x8B, 0xD9, 0x3A, 0xC2, 0x0F, 0x84};
constexpr uintptr_t kDestVtable = 0x121CC10;      // CHeroDestination (+0x960140, +0x9602A0)
constexpr uintptr_t kDestSetterSlot = 0x108;      // its virtual SetFollowed
constexpr uintptr_t kDestSetterVirtual = 0x962D20;
constexpr uintptr_t kDestSetterJmpAt = 0x962D45;  // jmp +0x9665A0
constexpr uint8_t kDestSetterJmpCode[] = {0xE9, 0x56, 0x38, 0x00, 0x00};
constexpr uintptr_t kWaypointVtable = 0x121D190;  // the destination's waypoint (+0x969520)
constexpr uintptr_t kDestFollowed = kPinDestFollowByte;
constexpr uint32_t kDestinationClass = 0x116;
constexpr uint64_t kPinTickMs = 1000;
constexpr uint64_t kPinRetryMs = 10000;
constexpr int kMostObjects = 4096;
constexpr size_t kDumpBytes = 0x100;
constexpr int kMostDumps = 4;

// The banners' strip (fortress_react's, the item banner's: ResolveHud.h).
constexpr float kBannerYawDeg = 20.0f;
constexpr float kBannerPitchDeg = -26.0f;
constexpr uint64_t kBannerMs = 5000;
constexpr uint64_t kTrackBannerMs = 3500;  // "Tracking: <tale>" after a pick on the war table
constexpr uint64_t kSameTextMs = 2000;
constexpr uint64_t kEveryMs = 10000;

uintptr_t Base() { return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)); }

// The only places memory is touched; no C++ objects here (__try).
bool Rd(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

uintptr_t P(uintptr_t address) {
    uintptr_t v = 0;
    return Rd(address, &v, sizeof(v)) && v >= 0x10000 && (v & 7) == 0 ? v : 0;
}

bool Same(uintptr_t address, const uint8_t* bytes, size_t size) {
    uint8_t buffer[64] = {};
    return size <= sizeof(buffer) && Rd(address, buffer, size) && std::memcmp(buffer, bytes, size) == 0;
}

// A NUL-terminated string at `address`, up to `most` bytes.
std::string Str(uintptr_t address, size_t most = 200) {
    std::string out;
    char c = 0;
    while (address && out.size() < most && Rd(address, &c, 1) && c) {
        out += c;
        ++address;
    }
    return out;
}

std::string Hex(uint64_t v) {
    char b[24];
    std::snprintf(b, sizeof(b), "0x%016llX", static_cast<unsigned long long>(v));
    return b;
}

// --- The one voice ---------------------------------------------------------------------------

std::atomic<uint64_t> g_lastTextHash{0};
std::atomic<uint64_t> g_lastTextMs{0};

uint64_t HashOf(const std::string& a, const std::string& b) {
    uint64_t h = 0xCBF29CE484222325ull;
    for (char c : a) h = (h ^ static_cast<uint8_t>(c)) * 0x100000001B3ull;
    h = (h ^ 0x1F) * 0x100000001B3ull;
    for (char c : b) h = (h ^ static_cast<uint8_t>(c)) * 0x100000001B3ull;
    return h;
}

// False: the same text went up within kSameTextMs.
bool Fresh(const std::string& a, const std::string& b) {
    const uint64_t h = HashOf(a, b), now = GetTickCount64();
    const uint64_t last = g_lastTextHash.exchange(h, std::memory_order_relaxed);
    const uint64_t at = g_lastTextMs.exchange(now, std::memory_order_relaxed);
    return !(last == h && now - at < kSameTextMs);
}

// --- The text-id probe and the hud's rows (the detour's side: lock-free) --------------------------

// A row as the game's packages hold them: {tbid, utf8}.
struct Row {
    int64_t tbid;
    const char* text;
};
// The hud's rows, swapped whole; old tables are kept (a caller may still hold a row).
struct HudTable {
    std::vector<std::string> texts;
    std::vector<Row> rows;
};

// banner's text slots: our own text ids (QuestBook.h NativeTextId) answered by the detour. A slot
// is filled before its id is handed to the game, and refilled only kNativeSlots banners later.
struct NativeSlot {
    Row row{0, nullptr};
    char text[kNativeTextBytes] = {};
    std::atomic<uint8_t> ready{0};
};
NativeSlot g_slots[kNativeSlots];
std::atomic<uint32_t> g_nativeSerial{0};
std::atomic<uint64_t> g_nativeReads{0};  // the game looked one of our ids up

// Fills the next slot with `text`; its text id.
uint64_t FillSlot(const std::string& text) {
    const uint32_t serial = g_nativeSerial.fetch_add(1, std::memory_order_relaxed);
    const uint64_t tbid = NativeTextId(serial);
    NativeSlot& slot = g_slots[NativeSlotOf(tbid)];
    slot.ready.store(0, std::memory_order_release);
    const size_t n = text.size() < kNativeTextBytes - 1 ? text.size() : kNativeTextBytes - 1;
    std::memcpy(slot.text, text.data(), n);
    slot.text[n] = 0;
    slot.row.tbid = static_cast<int64_t>(tbid);
    slot.row.text = slot.text;
    slot.ready.store(1, std::memory_order_release);
    return tbid;
}

safetyhook::InlineHook g_findHook;
std::atomic<bool> g_hooked{false};
std::atomic<bool> g_probe{false};
std::atomic<const HudTable*> g_hud{nullptr};
std::atomic<uint64_t> g_lookups{0};
std::atomic<uint64_t> g_replaced{0};
TextIdSet g_seen;

uintptr_t __fastcall FindDetour(uintptr_t dict, int64_t tbid) {
    g_lookups.fetch_add(1, std::memory_order_relaxed);
    if (IsNativeTextId(static_cast<uint64_t>(tbid))) {
        const NativeSlot& slot = g_slots[NativeSlotOf(static_cast<uint64_t>(tbid))];
        if (slot.ready.load(std::memory_order_acquire) && slot.row.tbid == tbid) {
            g_nativeReads.fetch_add(1, std::memory_order_relaxed);
            return reinterpret_cast<uintptr_t>(&slot.row);
        }
    }
    if (const HudTable* t = g_hud.load(std::memory_order_acquire)) {
        for (const Row& r : t->rows) {
            if (r.tbid == tbid) {
                g_replaced.fetch_add(1, std::memory_order_relaxed);
                return reinterpret_cast<uintptr_t>(&r);
            }
        }
    }
    const uintptr_t row = g_findHook.call<uintptr_t>(dict, tbid);
    if (g_probe.load(std::memory_order_relaxed)) g_seen.Insert(static_cast<uint64_t>(tbid), row);
    return row;
}

std::mutex g_hookMutex;
int g_hookTried = 0;  // g_hookMutex: 0 not yet, 1 in, -1 refused

// The detour, once, when the probe, the hud or the banner first wants it. Logged. Control thread.
bool EnsureHook() {
    std::lock_guard lock(g_hookMutex);
    if (g_hookTried) return g_hookTried > 0;
    const uintptr_t base = Base();
    if (!Same(base + kFind, kFindCode, sizeof(kFindCode))) {
        g_hookTried = -1;
        Log("%s: the text lookup Find (+0x%llX) is NOT this build's: not hooked (no text ids logged, no banner text)", kTag,
            static_cast<unsigned long long>(kFind));
        return false;
    }
    g_findHook = safetyhook::create_inline(reinterpret_cast<void*>(base + kFind), reinterpret_cast<void*>(&FindDetour));
    g_hookTried = g_findHook ? 1 : -1;
    g_hooked.store(g_hookTried > 0, std::memory_order_release);
    Log("%s: the text lookup Find(dict, tbid) (+0x%llX) checked and %s (lock-free; our banner text ids answered; with "
        "the probe each text id logged once, at most %zu)",
        kTag, static_cast<unsigned long long>(kFind), g_findHook ? "hooked" : "the hook FAILED", TextIdSet::kMost);
    return g_hookTried > 0;
}

// The HUD's enqueue (probe only, find-only: logs and calls the original). Each {kind, text id}
// once, at most TextIdSet::kMost a session; the detour only inserts and fills a ring slot.
safetyhook::InlineHook g_enqHook;
std::atomic<bool> g_enqHooked{false};
TextIdSet g_msgSeen;
constexpr size_t kMsgRing = 256;
std::atomic<uint64_t> g_msgTbid[kMsgRing] = {};
std::atomic<int32_t> g_msgKind[kMsgRing] = {};
std::atomic<uint8_t> g_msgReady[kMsgRing] = {};
std::atomic<uint32_t> g_msgHead{0};
uint32_t g_msgTail = 0;  // control thread
std::atomic<uint64_t> g_msgCount{0};

uintptr_t __fastcall EnqueueDetour(uintptr_t queue, uintptr_t item) {
    if (g_probe.load(std::memory_order_relaxed) && item) {
        g_msgCount.fetch_add(1, std::memory_order_relaxed);
        int32_t kind = -1;
        uint64_t tbid = 0;
        Rd(item + kItemKind, &kind, sizeof(kind));
        Rd(item + kItemText, &tbid, sizeof(tbid));
        const uint64_t key = (tbid ^ (static_cast<uint64_t>(static_cast<uint32_t>(kind)) * 0x9E3779B97F4A7C15ull)) | 1;
        if (g_msgSeen.Insert(key, 0)) {
            const uint32_t at = g_msgHead.fetch_add(1, std::memory_order_acq_rel) % kMsgRing;
            g_msgTbid[at].store(tbid, std::memory_order_relaxed);
            g_msgKind[at].store(kind, std::memory_order_relaxed);
            g_msgReady[at].store(1, std::memory_order_release);
        }
    }
    return g_enqHook.call<uintptr_t>(queue, item);
}

// The enqueue detour, once, with the probe. Logged. Control thread (g_hookMutex).
bool EnsureEnqueueHook() {
    static int tried = 0;
    std::lock_guard lock(g_hookMutex);
    if (tried) return tried > 0;
    const uintptr_t base = Base();
    if (!Same(base + kEnqueue, kEnqueueCode, sizeof(kEnqueueCode))) {
        tried = -1;
        Log("%s: probe: the HUD's enqueue (+0x%llX) is NOT this build's: no message kinds logged", kTag,
            static_cast<unsigned long long>(kEnqueue));
        return false;
    }
    g_enqHook = safetyhook::create_inline(reinterpret_cast<void*>(base + kEnqueue), reinterpret_cast<void*>(&EnqueueDetour));
    tried = g_enqHook ? 1 : -1;
    g_enqHooked.store(tried > 0, std::memory_order_release);
    Log("%s: probe: the HUD's enqueue Enqueue(queue, item) (+0x%llX) checked and %s (find-only: each kind and text id "
        "logged once)",
        kTag, static_cast<unsigned long long>(kEnqueue), g_enqHook ? "hooked" : "the hook FAILED");
    return tried > 0;
}

// --- The game thread's side: the load watch and the object counts -------------------------------

std::atomic<bool> g_loadSeen{false};  // a new Jin (a load) since the control thread last looked
uintptr_t g_jin = 0;                  // the game's thread
uint64_t g_nextCount = 0;             // the game's thread
int g_slotOk = 0;                     // the game's thread: 0 not checked, 1 ok, -1 not this build's

struct Counts {
    int n[kProbeClassCount] = {};
    bool read = false;
};
std::mutex g_countMutex;
Counts g_counts;                      // g_countMutex
int g_lastWaypoints = -1;             // the game's thread
int g_dumps = 0;                      // the game's thread
std::vector<std::string> g_dumpLines; // g_countMutex

// Class `id`'s live objects, at most kMostObjects; `first` the first one.
int CountClass(uintptr_t game, uint32_t id, uintptr_t* first) {
    uintptr_t o = P(game + kRegistry + static_cast<uintptr_t>(id) * 0x10);
    if (first) *first = o;
    int n = 0;
    while (o && n < kMostObjects) {
        ++n;
        o = P(o + kNext);
    }
    return n;
}

int g_followedOk = 0;          // the game's thread: 0 not checked, 1 ok, -1 not this build's
std::string g_lastFollowed;    // the game's thread

// The followed tale and the followed waypoints list (the guiding wind's), a line when either
// changes. Reads only. The game's thread.
void FollowedNow(uintptr_t base, std::vector<std::string>* lines) {
    if (!g_followedOk) {
        g_followedOk = Same(base + kFollowedCheckAt, kFollowedCheck, sizeof(kFollowedCheck)) &&
                               Same(base + kFollowedListCheckAt, kFollowedListCheck, sizeof(kFollowedListCheck))
                           ? 1
                           : -1;
        if (g_followedOk < 0) {
            lines->push_back(std::string(kTag) +
                             ": probe: the followed tale's and list's code (+0xBF7A40, +0x9650F0) is NOT this build's: not read");
        }
    }
    if (g_followedOk < 0) return;
    char b[200];
    std::string now;
    const uintptr_t m = P(base + kFollowedMission);
    if (m) {
        int32_t kind = -1;
        uint64_t title = 0;
        uint8_t flags = 0;
        int16_t task = -1;
        Rd(m + 0x40, &kind, sizeof(kind));
        Rd(m + 0x48, &title, sizeof(title));
        Rd(m + 0x60, &flags, sizeof(flags));
        Rd(m + 0xA, &task, sizeof(task));
        std::snprintf(b, sizeof(b), "the followed tale 0x%llX (task %d, kind %d, title text %s, display flags 0x%02X)",
                      static_cast<unsigned long long>(m), task, kind, Hex(title).c_str(), flags);
        now = b;
    } else {
        now = "no followed tale";
    }
    int32_t n = 0;
    const uintptr_t list = P(base + kFollowedList);
    Rd(base + kFollowedCount, &n, sizeof(n));
    if (n < 0 || n > 4096) n = 0;
    std::snprintf(b, sizeof(b), "; %d followed waypoint(s)", n);
    now += b;
    for (int i = 0; list && i < n && i < kMostFollowed; ++i) {
        const uintptr_t o = P(list + static_cast<uintptr_t>(i) * 8);
        const uintptr_t vt = o ? P(o) : 0;
        std::snprintf(b, sizeof(b), "%s 0x%llX (vtable +0x%llX)", i ? "," : ":", static_cast<unsigned long long>(o),
                      static_cast<unsigned long long>(vt > base ? vt - base : 0));
        now += b;
    }
    if (now == g_lastFollowed) return;
    g_lastFollowed = now;
    lines->push_back(std::string(kTag) + ": probe: " + now);
}

void CountNow() {
    const uintptr_t base = Base();
    if (!g_slotOk) {
        g_slotOk = Same(base + kSlotFn, kSlotCode, sizeof(kSlotCode)) ? 1 : -1;
        if (g_slotOk < 0) {
            std::lock_guard lock(g_countMutex);
            g_dumpLines.push_back(std::string(kTag) +
                                  ": probe: the class registry's slot code (+0x85F2A0) is NOT this build's: no counts");
        }
    }
    if (g_slotOk < 0) return;
    const uintptr_t game = base + kGame;
    Counts c;
    c.read = true;
    uintptr_t waypoint = 0;
    for (size_t i = 0; i < kProbeClassCount; ++i) {
        c.n[i] = CountClass(game, kProbeClasses[i].id, i == kWaypointClass ? &waypoint : nullptr);
    }
    std::vector<std::string> lines;
    const int w = c.n[kWaypointClass];
    if (g_lastWaypoints >= 0 && w != g_lastWaypoints && waypoint && g_dumps < kMostDumps) {
        ++g_dumps;
        uint8_t bytes[kDumpBytes] = {};
        const bool ok = Rd(waypoint, bytes, sizeof(bytes));
        char head[160];
        std::snprintf(head, sizeof(head), "%s: probe: waypoints %d -> %d: the first one at 0x%llX%s (dump %d of %d)", kTag,
                      g_lastWaypoints, w, static_cast<unsigned long long>(waypoint), ok ? "" : " did NOT read", g_dumps,
                      kMostDumps);
        lines.push_back(head);
        for (size_t at = 0; ok && at < kDumpBytes; at += 32) {
            std::string l = std::string(kTag) + ": probe:   +" + std::to_string(at) + ":";
            char b[4];
            for (size_t k = 0; k < 32; ++k) {
                std::snprintf(b, sizeof(b), " %02X", bytes[at + k]);
                l += b;
            }
            lines.push_back(l);
        }
    }
    g_lastWaypoints = w;
    FollowedNow(base, &lines);
    std::lock_guard lock(g_countMutex);
    g_counts = c;
    for (std::string& l : lines) g_dumpLines.push_back(std::move(l));
}

// --- banner: the game thread's side ---------------------------------------------------------------

std::atomic<int> g_nativeCode{0};  // 0 not checked, 1 this build's (and Find hooked), -1 not
std::mutex g_nativeMutex;
NativeQueue g_native;              // g_nativeMutex (the game's thread only try_locks it)
std::atomic<bool> g_nativeWanted{false};
std::atomic<uint64_t> g_nativePosted{0};
uintptr_t g_heldItem = 0;          // the game's thread: our one reference to the last item
uint64_t g_heldAtMs = 0;           // ... since (dropped kNativeHoldMs later: the banner goes with it)
std::vector<NativeItem> g_nativeFailed;  // g_countMutex: the game's thread could not put them up
std::atomic<int> g_kind{kAlertKind};     // the banner's kind (banner_tale: MissionStart)

void Headset(const NativeItem& i) {
    if (i.alert) {
        xr::debugpanellayer::ShowAlert(i.title, i.body, i.ms);
    } else {
        xr::debugpanellayer::ShowBanner(i.body, i.ms, i.yawDeg, i.pitchDeg);
    }
}


using PostFn = uintptr_t(__fastcall*)(int, int64_t, uintptr_t, int);
using ReleaseFn = void(__fastcall*)(uintptr_t);

// PostMessage(kind, tbid, nullptr, -1), as the game's Alert does; the item kept with one
// reference (the last one's dropped), as its callers keep theirs. False: an exception. No C++
// objects here (__try).
bool CallPost(uintptr_t base, int kind, uint64_t tbid, uintptr_t* item) {
    __try {
        const uintptr_t it = reinterpret_cast<PostFn>(base + kPostMessage)(kind, static_cast<int64_t>(tbid), 0, -1);
        *item = it;
        if (it) ++*reinterpret_cast<volatile int32_t*>(it + kItemRefs);
        const uintptr_t old = g_heldItem;
        g_heldItem = it;
        if (old && --*reinterpret_cast<volatile int32_t*>(old + kItemRefs) == 0) {
            reinterpret_cast<ReleaseFn>(base + kRelease)(old);
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Our reference to the last item dropped: the game's Alert is up exactly as long as one is held
// (QuestBook.h kNativeHoldMs), as its own caller (+0x905BE0) drops its when the alert's condition
// clears. False: an exception. No C++ objects here (__try).
bool CallDrop(uintptr_t base) {
    __try {
        const uintptr_t old = g_heldItem;
        g_heldItem = 0;
        if (old && --*reinterpret_cast<volatile int32_t*>(old + kItemRefs) == 0) {
            reinterpret_cast<ReleaseFn>(base + kRelease)(old);
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// At most one banner every 2 s, in play with no menu up; each taken down kNativeHoldMs after it
// went up. The game's thread.
void PostNative(uint64_t now, std::vector<std::string>* lines, std::vector<NativeItem>* failed) {
    if (g_nativeCode.load(std::memory_order_acquire) <= 0) return;
    if (g_heldItem && NativeHoldOver(g_heldAtMs, now)) {
        const uintptr_t old = g_heldItem;
        const bool dropped = CallDrop(Base());
        char b[64];
        std::snprintf(b, sizeof(b), "%llu", static_cast<unsigned long long>(now - g_heldAtMs));
        lines->push_back(std::string(kTag) + ": native: the game's item " + Hex(old) + " let go after " + b +
                         " ms (" + (dropped ? "our reference dropped: its banner goes" : "an exception: not touched again") +
                         ")");
        g_heldItem = 0;
    }
    NativeItem item;
    {
        std::unique_lock lock(g_nativeMutex, std::try_to_lock);
        if (!lock.owns_lock() || !g_native.TakeDue(now, &item)) return;
    }
    const uint64_t tbid = FillSlot(item.text);
    uintptr_t it = 0;
    const bool ok = CallPost(Base(), item.kind, tbid, &it);
    char b[96];
    std::snprintf(b, sizeof(b), "kind %d %s", item.kind, MessageKindName(item.kind));
    if (ok && it) {
        g_heldAtMs = now;
        g_nativePosted.fetch_add(1, std::memory_order_relaxed);
        lines->push_back(std::string(kTag) + ": native: " + b + " \"" + item.text + "\" (tbid " + Hex(tbid) +
                         ", the game's item " + Hex(it) + ")");
    } else {
        lines->push_back(std::string(kTag) + ": native: " + b + " \"" + item.text + "\" NOT put up (" +
                         (ok ? "the game made no item" : "an exception in the call") + "): the headset banner instead");
        failed->push_back(item);
    }
}

// --- pin: the game thread's side ------------------------------------------------------------------

int g_pinCode = 0;                      // the game's thread: 0 not checked, 1 ok, -1 not this build's
std::atomic<uint64_t> g_pinWant{0};     // PinOrder, from the control thread
std::atomic<uint64_t> g_pinRecord{0};
std::atomic<bool> g_pinOrdered{false};  // the control thread has read the ini and ordered
struct PinCur {
    uint64_t id = 0;
    uintptr_t ptr = 0;
    bool owned = false;
};
PinCur g_pinCur;                        // the game's thread
uint64_t g_pinNext = 0, g_pinVerify = 0;  // the game's thread
uint64_t g_pinMissing = 0;              // the game's thread: the place last not found (logged once)
std::atomic<int> g_pinState{0};         // for the summary: 0 none, 1 ours, 2 the player's, 3 not found yet
std::atomic<uint64_t> g_pinShown{0};    // the place g_pinState is about
std::vector<std::pair<char, uint64_t>> g_pinReports;  // g_countMutex: 'R' released, 'N' not ours

// Only after ReadPinTarget said Ok for `dest` on this tick (the game's thread).
bool CallSetFollowed(uintptr_t base, uintptr_t dest, bool on) {
    __try {
        reinterpret_cast<void(__fastcall*)(uintptr_t, bool)>(base + kDestSetFollowed)(dest, on);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The pin's target as it is now (QuestBook.h GuardPinTarget): a CHeroDestination with the
// destination's setter in its slot and a 0/1 follow byte, or not touched at all.
struct PinRead {
    PinGuard guard = PinGuard::NotDestination;
    uintptr_t vtable = 0;
    uint8_t followed = 0;       // the destination's own byte (+0x220)
    int waypointFollowed = -1;  // its waypoint's byte (+0x244), -1 no waypoint or not one
    uint64_t banner = 0;        // +0x240, the field the old setter broke (for the proof line)
    uint32_t discovery = 0;     // +0x248
};
PinRead ReadPinTarget(uintptr_t base, uintptr_t dest) {
    PinRead r;
    uintptr_t slot = 0;
    uint8_t byte = 0;
    if (!Rd(dest, &r.vtable, sizeof(r.vtable))) r.vtable = 0;
    if (r.vtable >= 0x10000) Rd(r.vtable + kDestSetterSlot, &slot, sizeof(slot));
    const int followByte = Rd(dest + kDestFollowed, &byte, 1) ? byte : -1;
    r.guard = GuardPinTarget(r.vtable, base + kDestVtable, slot, base + kDestSetterVirtual, followByte);
    if (r.guard != PinGuard::Ok) return r;
    r.followed = byte;
    Rd(dest + kPinDestBannerRef, &r.banner, sizeof(r.banner));
    Rd(dest + kPinDestDiscovery, &r.discovery, sizeof(r.discovery));
    const uintptr_t w = P(dest + kPinDestWaypoint);
    uintptr_t wvt = 0;
    uint8_t wb = 0;
    if (w && Rd(w, &wvt, sizeof(wvt)) && wvt == base + kWaypointVtable && Rd(w + kPinWaypointFollowByte, &wb, 1) &&
        wb <= 1) {
        r.waypointFollowed = wb;
    }
    return r;
}

std::string PinRefusal(uintptr_t base, uintptr_t dest, const PinRead& r) {
    char b[160];
    std::snprintf(b, sizeof(b), "destination 0x%016llX is %s (vtable +0x%llX, the destination's +0x%llX): not touched",
                  static_cast<unsigned long long>(dest), PinGuardName(r.guard),
                  static_cast<unsigned long long>(r.vtable > base ? r.vtable - base : 0),
                  static_cast<unsigned long long>(kDestVtable));
    return b;
}

// After a call: the destination's bytes, and the proof that its banner pointer (+0x240) and its
// discovery field (+0x248) are as before.
std::string PinAfter(const PinRead& before, const PinRead& after) {
    char b[200];
    const bool kept = before.banner == after.banner && before.discovery == after.discovery;
    std::snprintf(b, sizeof(b),
                  "its follow byte (+0x220) %u, its waypoint's (+0x244) %d; its banner pointer (+0x240) 0x%016llX and "
                  "discovery (+0x248) 0x%X %s",
                  after.followed, after.waypointFollowed, static_cast<unsigned long long>(after.banner),
                  after.discovery, kept ? "kept" : "CHANGED during the call");
    return b;
}

// The place's destination now (the territory book's id, as TerritoryGame's IdOf): 1 found, 0 not
// there, -1 the locations did not read (a load, the title world: try again later).
int FindDest(uint64_t id, uintptr_t* dest) {
    std::vector<occupation::Location> locs;
    int bad = 0;
    if (!occupation::ReadLocations(&locs, &bad)) return -1;
    for (const occupation::Location& l : locs) {
        if (l.classId == kDestinationClass && territory::IdOf(l) == id) {
            *dest = l.ptr;
            return 1;
        }
    }
    return 0;
}

// `dest` is still a live destination (the class registry's list, and ReadPinTarget's checks),
// and its own follow byte.
bool LiveFollowed(uintptr_t base, uintptr_t dest, uint8_t* followed) {
    uintptr_t o = P(base + kGame + kRegistry + static_cast<uintptr_t>(kDestinationClass) * 0x10);
    for (int n = 0; o && n < kMostObjects; ++n, o = P(o + kNext)) {
        if (o != dest) continue;
        const PinRead r = ReadPinTarget(base, dest);
        if (r.guard != PinGuard::Ok) return false;
        *followed = r.followed;
        return true;
    }
    return false;
}

std::string PinName(uint64_t id) {
    tt::Place p;
    char b[64];
    std::snprintf(b, sizeof(b), " (0x%016llX)", static_cast<unsigned long long>(id));
    return (tt::Global().Get(id, &p) ? ShortPlace(p) : std::string("a place")) + b;
}

// Unfollows `id`'s destination if it is followed. True when done with it (unfollowed, not
// followed, or not in this world); false to try again (the locations did not read).
bool LetGo(uintptr_t base, uint64_t id, const char* why, std::vector<std::string>* lines) {
    uintptr_t dest = 0;
    const int found = FindDest(id, &dest);
    if (found < 0) return false;
    if (found == 0) {
        lines->push_back(std::string(kTag) + ": pin: " + PinName(id) + " is not in this world: nothing to unfollow (" + why + ")");
        return true;
    }
    const PinRead before = ReadPinTarget(base, dest);
    if (before.guard != PinGuard::Ok) {
        lines->push_back(std::string(kTag) + ": pin: " + PinName(id) + " NOT unfollowed: " + PinRefusal(base, dest, before) +
                         " (" + why + ")");
        return true;
    }
    if (!before.followed) {
        lines->push_back(std::string(kTag) + ": pin: " + PinName(id) + " is not followed now (its waypoint's byte " +
                         std::to_string(before.waypointFollowed) + "): left as it is (" + why + ")");
        return true;
    }
    const bool ok = CallSetFollowed(base, dest, false);
    const PinRead after = ReadPinTarget(base, dest);
    const bool done = ok && after.guard == PinGuard::Ok && !after.followed;
    lines->push_back(std::string(kTag) + ": pin: " + PinName(id) + (done ? " unfollowed" : " NOT unfollowed") + " (" + why +
                     "; the destination's own SetFollowed(dest, 0) +0x9665A0: " + PinAfter(before, after) + ")");
    return true;
}

void Report(char what, uint64_t id) {
    std::lock_guard lock(g_countMutex);
    g_pinReports.emplace_back(what, id);
}

// Once a second in play with no menu up. The game's thread.
void PinTick(uint64_t now, std::vector<std::string>* lines) {
    if (now < g_pinNext || !g_pinOrdered.load(std::memory_order_acquire)) return;
    g_pinNext = now + kPinTickMs;
    const uintptr_t base = Base();
    PinOrder o;
    o.want = g_pinWant.load(std::memory_order_acquire);
    o.record = g_pinRecord.load(std::memory_order_acquire);
    const PinStep step = PlanPin(g_pinCur.id, o);
    if (step == PinStep::Nothing && !g_pinCur.id) return;
    if (!g_pinCode) {
        uintptr_t slot = 0;
        const bool code = Same(base + kDestSetFollowed, kDestSetFollowedCode, sizeof(kDestSetFollowedCode));
        const bool slotOk = Rd(base + kDestVtable + kDestSetterSlot, &slot, sizeof(slot)) && slot == base + kDestSetterVirtual;
        const bool jmp = Same(base + kDestSetterJmpAt, kDestSetterJmpCode, sizeof(kDestSetterJmpCode));
        g_pinCode = code && slotOk && jmp ? 1 : -1;
        char b[200];
        std::snprintf(b, sizeof(b),
                      ": pin: the destination's own SetFollowed (+0x9665A0, its follow byte +0x220; not the waypoint's "
                      "+0x96E760) %s (code %s, vtable slot %s, jmp %s)",
                      g_pinCode > 0 ? "checked: the guiding wind can be pointed" : "is NOT this build's: nothing followed",
                      code ? "ok" : "differs", slotOk ? "ok" : "differs", jmp ? "ok" : "differs");
        lines->push_back(std::string(kTag) + b);
    }
    if (g_pinCode < 0) return;
    switch (step) {
        case PinStep::Release: {
            const PinCur cur = g_pinCur;
            if (cur.owned && !LetGo(base, cur.id, o.want ? "another quest is picked" : "the quest ended or pin is off", lines)) {
                g_pinNext = now + kPinRetryMs;
                return;
            }
            if (!cur.owned) {
                lines->push_back(std::string(kTag) + ": pin: " + PinName(cur.id) +
                                 " left followed: the player's own track, not ours");
            }
            g_pinCur = PinCur{};
            g_pinState.store(0, std::memory_order_relaxed);
            Report('R', cur.id);
            return;
        }
        case PinStep::Sweep:
            if (!LetGo(base, o.record, "ours from before (a load or a crash)", lines)) {
                g_pinNext = now + kPinRetryMs;
                return;
            }
            Report('R', o.record);
            return;
        case PinStep::Follow: {
            uintptr_t dest = 0;
            const int found = FindDest(o.want, &dest);
            const PinRead before = found > 0 ? ReadPinTarget(base, dest) : PinRead{};
            if (found > 0 && before.guard != PinGuard::Ok) {
                lines->push_back(std::string(kTag) + ": pin: " + PinName(o.want) + " NOT followed: " +
                                 PinRefusal(base, dest, before) + "; tried again in 10 s");
                g_pinState.store(3, std::memory_order_relaxed);
                g_pinShown.store(o.want, std::memory_order_relaxed);
                g_pinNext = now + kPinRetryMs;
                return;
            }
            // Followed now: ours through the destination, or the player's map track (its waypoint).
            const bool followed = before.followed != 0 || before.waypointFollowed == 1;
            if (found <= 0) {
                if (found == 0 && g_pinMissing != o.want) {
                    g_pinMissing = o.want;
                    lines->push_back(std::string(kTag) + ": pin: " + PinName(o.want) +
                                     " has no destination in this world yet: tried again every 10 s");
                }
                g_pinState.store(3, std::memory_order_relaxed);
                g_pinShown.store(o.want, std::memory_order_relaxed);
                g_pinNext = now + kPinRetryMs;
                return;
            }
            const PinFollow f = OnFollow(followed, o.want == o.record);
            if (f == PinFollow::NotOurs) {
                g_pinCur = PinCur{o.want, dest, false};
                g_pinState.store(2, std::memory_order_relaxed);
                g_pinShown.store(o.want, std::memory_order_relaxed);
                lines->push_back(std::string(kTag) + ": pin: " + PinName(o.want) +
                                 " is followed already (the player's own track): left as the player's, never unfollowed by us");
                Report('N', o.want);
                return;
            }
            bool ok = true;
            PinRead after = before;
            if (f == PinFollow::Follow) {
                ok = CallSetFollowed(base, dest, true);
                after = ReadPinTarget(base, dest);
            }
            if (!ok || after.guard != PinGuard::Ok || !after.followed) {
                lines->push_back(std::string(kTag) + ": pin: " + PinName(o.want) + " NOT followed (" +
                                 (ok ? "its byte stayed 0" : "an exception in the call") + "): tried again in 10 s");
                g_pinNext = now + kPinRetryMs;
                return;
            }
            g_pinCur = PinCur{o.want, dest, true};
            g_pinVerify = now + kEveryMs;
            g_pinState.store(1, std::memory_order_relaxed);
            g_pinShown.store(o.want, std::memory_order_relaxed);
            int32_t n = 0;
            Rd(base + kFollowedCount, &n, sizeof(n));
            lines->push_back(std::string(kTag) + ": pin: " + PinName(o.want) +
                             (f == PinFollow::Adopt ? " still followed from before a load: kept as ours"
                                                    : " followed: the guiding wind and the tracked mark point there") +
                             " (destination " + Hex(dest) + ", " + std::to_string(n) +
                             " followed in all; probably saved with the game: tsushimavr_quests.ini pinned= clears it on a load)");
            lines->push_back(std::string(kTag) + ": pin: " + PinName(o.want) +
                             (f == PinFollow::Follow ? ": the destination's own SetFollowed(dest, 1) +0x9665A0: "
                                                     : ": as found: ") +
                             PinAfter(before, after));
            return;
        }
        case PinStep::Nothing:
            break;
    }
    // Ours still followed? Every 10 s.
    if (!g_pinCur.owned || now < g_pinVerify) return;
    g_pinVerify = now + kEveryMs;
    uint8_t followed = 0;
    if (!LiveFollowed(base, g_pinCur.ptr, &followed)) {
        lines->push_back(std::string(kTag) + ": pin: " + PinName(g_pinCur.id) +
                         "'s destination is gone (the world changed): found again");
        g_pinCur = PinCur{};  // Follow again (the record adopts it if still followed)
        return;
    }
    if (!followed) {
        lines->push_back(std::string(kTag) + ": pin: " + PinName(g_pinCur.id) +
                         " was unfollowed by the game or the player: left alone until another quest is picked");
        g_pinCur.owned = false;
        g_pinState.store(2, std::memory_order_relaxed);
        Report('N', g_pinCur.id);
    }
}

// --- The control thread's side -------------------------------------------------------------------

std::mutex g_mu;
Settings g_settings;              // g_mu
bool g_settingsRead = false;      // g_mu
Book g_book;                      // g_mu
Saved g_saved;                    // g_mu
std::wstring g_savePath;          // g_mu: empty until the mod's save folder is known
bool g_savedRead = false;         // g_mu
std::atomic<bool> g_on{false};
std::atomic<bool> g_alert{false};

std::mutex g_movedMutex;
std::vector<tt::Change> g_moved;  // g_movedMutex: the territory book's moves, in order

uint64_t g_seenRevision = ~0ull;  // control thread
uint64_t g_quietUntil = 0;        // control thread: a load's findings are quiet until then
constexpr uint64_t kLoadQuietMs = 30000;
bool g_phaseSaid = false;         // control thread
uint64_t g_nextReport = 0;        // control thread
std::string g_lastReport;         // control thread
uint64_t g_lastLookups = 0;       // control thread
bool g_hudSaid = false, g_mapSaid = false;  // control thread
std::vector<const HudTable*> g_hudTables;   // control thread: every table made, never freed

std::string ReadAll(const std::wstring& path, bool* there) {
    std::ifstream f(path, std::ios::binary);
    *there = static_cast<bool>(f);
    if (!f) return {};
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

// Written whole to `<path>.tmp`, then renamed over `path` (as the war table's save).
bool WriteAtomic(const std::wstring& path, const std::string& text) {
    const std::wstring tmp = path + L".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f << text;
        f.flush();
        if (!f) return false;
    }
    return MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}

void SaveLocked() {
    if (g_savePath.empty()) return;
    if (!WriteAtomic(g_savePath, SaveText(g_saved))) {
        Log("%s: could not write tsushimavr_quests.ini (error %lu)", kTag, GetLastError());
    }
}

void Listen() {
    static std::once_flag once;
    std::call_once(once, [] {
        tt::Global().Listen([](const tt::Change& c) {
            if (!g_on.load(std::memory_order_relaxed)) return;
            std::lock_guard lock(g_movedMutex);
            if (g_moved.size() < 256) g_moved.push_back(c);
        });
    });
}

// The book's events: logged, and the ones nobody else announces put up. g_mu held.
void Tell(const std::vector<Event>& events, const Settings& s) {
    for (const Event& e : events) {
        Log("%s", Line(e).c_str());
        const std::string banner = BannerOf(e);
        if (s.alert && !banner.empty()) {
            Log("%s: alert: \"%s\"", kTag, banner.c_str());
            ShowBanner(kTag, banner, kBannerMs, kBannerYawDeg, kBannerPitchDeg, NativeBannerOf(e));
        }
    }
}

// The war phase: worked out from the book, logged when it changes (and once a launch), kept in
// the ini; a phase reached for the first time is announced. g_mu held.
void PhaseLocked(const std::vector<tt::Place>& places, const Settings& s) {
    if (places.empty()) return;  // the book is not filled yet (a load in progress)
    const int phase = PhaseOf(places);
    const PhaseCount c = CountHeld(places);
    if (phase != g_saved.phase || !g_phaseSaid) {
        Log("%s: the war phase: %d %s (%s)%s; %d village(s) and %d camp(s) or castle(s) held of %d places", kTag, phase,
            PhaseName(phase), PhaseText(phase),
            phase != g_saved.phase ? (std::string("; was ") + std::to_string(g_saved.phase) + " " + PhaseName(g_saved.phase)).c_str()
                                   : "",
            c.heldVillages, c.heldOthers, c.known);
        g_phaseSaid = true;
    }
    bool changed = phase != g_saved.phase;
    g_saved.phase = phase;
    if (phase > g_saved.reached) {
        g_saved.reached = phase;
        changed = true;
        const std::string text = std::string("The war: ") + PhaseName(phase) + ", " + PhaseText(phase);
        Log("%s: the war phase %d reached for the first time%s", kTag, phase, s.alert ? ": banner" : " (no_alert: no banner)");
        if (s.alert) {
            ShowBanner(kTag, text, kBannerMs + 2000, kBannerYawDeg, kBannerPitchDeg,
                       NativeClip(std::string("The war: ") + PhaseName(phase)));
        }
    }
    if (changed) SaveLocked();
}

// The hud's rows for the tracked quest (none until the probe's run names the text ids). g_mu held.
void HudLocked(const Settings& s, const std::vector<tt::Place>& places) {
    (void)places;
    std::vector<std::pair<uint64_t, std::string>> rows;
    if (s.on && s.hud) {
        const Quest* t = g_book.Tracked(g_saved.tracked, false, 0, 0);
        rows = HudRows(t);
        if (!g_hudSaid) {
            g_hudSaid = true;
            Log("%s: hud: %s", kTag,
                HudTexts().empty() ? "no text ids known yet (the probe's run names them): none of the game's texts is replaced"
                                   : "the tracked quest's words replace the game's texts listed in QuestBook.h HudTexts");
        }
    } else {
        g_hudSaid = false;
    }
    const HudTable* now = g_hud.load(std::memory_order_acquire);
    if (rows.empty()) {
        if (now) {
            g_hud.store(nullptr, std::memory_order_release);
            Log("%s: hud: nothing replaced now", kTag);
        }
        return;
    }
    if (!EnsureHook()) return;
    auto* t = new HudTable;
    t->texts.reserve(rows.size());
    for (const auto& r : rows) t->texts.push_back(r.second);
    for (size_t i = 0; i < rows.size(); ++i) t->rows.push_back(Row{static_cast<int64_t>(rows[i].first), t->texts[i].c_str()});
    // Only when the rows differ.
    bool same = now && now->rows.size() == t->rows.size();
    for (size_t i = 0; same && i < t->rows.size(); ++i) {
        same = now->rows[i].tbid == t->rows[i].tbid && now->texts[i] == t->texts[i];
    }
    if (same) {
        delete t;
        return;
    }
    g_hudTables.push_back(t);
    g_hud.store(t, std::memory_order_release);
    Log("%s: hud: %zu of the game's texts replaced by the tracked quest's words", kTag, t->rows.size());
}

// banner: wanted, its kind, and the game's code checked once (with the text lookup's detour).
// Control thread.
void NativeSwitch(const Settings& s) {
    const bool want = s.on && s.banner;
    g_kind.store(s.bannerTale ? kMissionStartKind : kAlertKind, std::memory_order_relaxed);
    if (want && g_nativeCode.load(std::memory_order_acquire) == 0) {
        const uintptr_t base = Base();
        const bool post = Same(base + kPostMessage, kPostMessageCode, sizeof(kPostMessageCode));
        const bool kind = Same(base + kSetKind, kSetKindCode, sizeof(kSetKindCode));
        const bool release = Same(base + kRelease, kReleaseCode, sizeof(kReleaseCode));
        const bool find = post && kind && release && EnsureHook();
        g_nativeCode.store(find ? 1 : -1, std::memory_order_release);
        Log("%s: native: the game's banner call PostMessage (+0x%llX) %s, its enqueue (+0x%llX) %s, the release "
            "(+0x%llX) %s, the text lookup %s: %s",
            kTag, static_cast<unsigned long long>(kPostMessage), post ? "checked" : "NOT this build's",
            static_cast<unsigned long long>(kSetKind), kind ? "checked" : "NOT this build's",
            static_cast<unsigned long long>(kRelease), release ? "checked" : "NOT this build's",
            find ? "hooked" : "not hooked",
            find ? "quest alerts go up as the game's own banner (in play, no menu up); the headset banner is the fallback"
                 : "the headset banner only");
    }
    if (want != g_nativeWanted.load(std::memory_order_relaxed)) {
        Log("%s: native: the game's banner %s (kind %d %s)", kTag, want ? "used for quest alerts" : "not used: headset banners only",
            g_kind.load(std::memory_order_relaxed), MessageKindName(g_kind.load(std::memory_order_relaxed)));
    }
    g_nativeWanted.store(want, std::memory_order_relaxed);
}

// The game thread's lines, its failed banners and the banners that waited too long (to the
// headset). Control thread.
void DrainGame(uint64_t now) {
    std::vector<std::string> lines;
    std::vector<NativeItem> failed;
    {
        std::lock_guard lock(g_countMutex);
        lines.swap(g_dumpLines);
        failed.swap(g_nativeFailed);
    }
    for (const std::string& l : lines) Log("%s", l.c_str());
    std::vector<NativeItem> stale;
    {
        std::lock_guard lock(g_nativeMutex);
        stale = g_native.TakeStale(now);
        if (!g_nativeWanted.load(std::memory_order_relaxed)) {
            // banner turned off: the waiting ones go to the headset now.
            for (NativeItem& i : g_native.TakeStale(~0ull >> 1)) stale.push_back(std::move(i));
        }
    }
    for (const NativeItem& i : stale) {
        Log("%s: native: \"%s\" waited %llu ms (a menu, a load): the headset banner instead", kTag, i.text.c_str(),
            static_cast<unsigned long long>(now - i.atMs));
        Headset(i);
    }
    for (const NativeItem& i : failed) Headset(i);
    static uint64_t lastReads = 0;
    const uint64_t reads = g_nativeReads.load(std::memory_order_relaxed);
    if (reads != lastReads) {
        Log("%s: native: the game read our banner text %llu time(s) so far (%llu banner(s) put up)", kTag,
            static_cast<unsigned long long>(reads), static_cast<unsigned long long>(g_nativePosted.load(std::memory_order_relaxed)));
        lastReads = reads;
    }
}

PinControl g_pinControl;           // g_mu
uint64_t g_pinSaidWant = ~0ull, g_pinSaidRecord = ~0ull;  // g_mu

// pin: the place to follow from the war table's pick; the ini's record first; the game thread's
// reports. g_mu held.
void PinLocked(const Settings& s) {
    if (!g_savedRead) return;
    std::vector<std::pair<char, uint64_t>> reports;
    {
        std::lock_guard lock(g_countMutex);
        reports.swap(g_pinReports);
    }
    bool write = false;
    for (const auto& [what, id] : reports) {
        write = (what == 'N' ? g_pinControl.NotOurs(id, &g_saved.pinned) : g_pinControl.Released(id, &g_saved.pinned)) || write;
    }
    const uint64_t target = PinTarget(s, g_book, g_saved.tracked);
    const PinOrder o = g_pinControl.Step(target, &g_saved.pinned);
    if (o.wrote || write) SaveLocked();
    if (o.want != g_pinSaidWant || o.record != g_pinSaidRecord) {
        Log("%s: pin: %s%s%s (tsushimavr_quests.ini pinned=%llu)", kTag,
            o.want ? ("follow " + PinName(o.want)).c_str() : (target ? "waiting: the earlier one is let go first" : "nothing to follow"),
            o.record && o.record != o.want ? "; let go of ours from before: " : "",
            o.record && o.record != o.want ? PinName(o.record).c_str() : "", static_cast<unsigned long long>(g_saved.pinned));
        g_pinSaidWant = o.want;
        g_pinSaidRecord = o.record;
    }
    g_pinWant.store(o.want, std::memory_order_release);
    g_pinRecord.store(o.record, std::memory_order_release);
    g_pinOrdered.store(true, std::memory_order_release);
}

// The probe's lines: new text ids, and every 10 s the counts. Control thread.
void ProbeLines(const Settings& s, uint64_t now) {
    if (s.probe && !EnsureHook()) return;
    std::vector<std::string> dumps;
    Counts counts;
    {
        std::lock_guard lock(g_countMutex);
        dumps.swap(g_dumpLines);
        counts = g_counts;
    }
    for (const std::string& l : dumps) Log("%s", l.c_str());
    if (s.probe) EnsureEnqueueHook();
    int up = 0, first = -1;
    const bool screens = gamemenu::MenuScreens(&up, &first);
    // The HUD's new {kind, text id} pairs (the text itself is logged by the Find probe's line).
    for (uint32_t head = g_msgHead.load(std::memory_order_acquire); g_msgTail != head; ++g_msgTail) {
        const uint32_t at = g_msgTail % kMsgRing;
        if (!g_msgReady[at].exchange(0, std::memory_order_acquire)) break;
        const int kind = g_msgKind[at].load(std::memory_order_relaxed);
        Log("%s: message: kind %d %s, text %s (screen up: %d %s)", kTag, kind, MessageKindName(kind),
            Hex(g_msgTbid[at].load(std::memory_order_relaxed)).c_str(), screens ? up : -1,
            screens && first >= 0 ? gamemenu::ScreenName(first) : "none");
    }
    if (!g_hooked.load(std::memory_order_acquire)) return;
    for (const auto& [id, row] : g_seen.TakeNew(200)) {
        const std::string text = row ? LogText(Str(P(row + 8))) : std::string();
        Log("%s: text %s = \"%s\"%s (screen up: %d %s)", kTag, Hex(id).c_str(), text.c_str(),
            row ? "" : " [not found]", screens ? up : -1, screens && first >= 0 ? gamemenu::ScreenName(first) : "none");
    }
    if (!s.probe || now < g_nextReport) return;
    g_nextReport = now + kEveryMs;
    const uint64_t lookups = g_lookups.load(std::memory_order_relaxed);
    Log("%s: probe: %llu text lookups in the last 10 s, %zu text ids seen (%llu not kept: the table is full), %llu replaced; "
        "%llu HUD messages enqueued, %zu kinds and texts seen",
        kTag, static_cast<unsigned long long>(lookups - g_lastLookups), g_seen.Count(),
        static_cast<unsigned long long>(g_seen.Dropped()),
        static_cast<unsigned long long>(g_replaced.load(std::memory_order_relaxed)),
        static_cast<unsigned long long>(g_msgCount.load(std::memory_order_relaxed)), g_msgSeen.Count());
    g_lastLookups = lookups;
    if (counts.read) {
        std::string l = std::string(kTag) + ": live:";
        for (size_t i = 0; i < kProbeClassCount; ++i) {
            l += (i ? ", " : " ") + std::to_string(counts.n[i]) + " " + kProbeClasses[i].name;
        }
        Log("%s", l.c_str());
    } else {
        Log("%s: live: not counted yet (counted in play, every 10 s)", kTag);
    }
}

// The game's own banner when it is wanted and this build's; false: the headset's.
bool QueueNative(const char* source, const NativeItem& item) {
    if (!g_nativeWanted.load(std::memory_order_relaxed) || g_nativeCode.load(std::memory_order_acquire) <= 0 ||
        item.text.empty()) {
        return false;
    }
    bool queued = false;
    {
        std::lock_guard lock(g_nativeMutex);
        queued = g_native.Push(item);
    }
    // Any thread (fortress_react's level banner comes from the game's): the line is logged by the
    // control thread.
    std::lock_guard lock(g_countMutex);
    g_dumpLines.push_back(std::string(kTag) + ": native: " + (source ? source : "?") + "'s \"" + item.text + "\" " +
                          (queued ? "queued for the game's banner (the headset banner if it waits 15 s)"
                                  : "dropped (the same text just went up)"));
    return true;
}

}  // namespace

void ShowAlert(const char* source, const std::string& title, const std::string& body, uint64_t ms,
               const std::string& native) {
    if (!Fresh(title, body)) return;
    NativeItem i;
    i.text = NativeClip(native.empty() ? NativeLine(title, body) : native);
    i.kind = g_kind.load(std::memory_order_relaxed);
    i.atMs = GetTickCount64();
    i.alert = true;
    i.title = title;
    i.body = body;
    i.ms = ms;
    if (QueueNative(source, i)) return;
    Headset(i);
}

void ShowBanner(const char* source, const std::string& text, uint64_t ms, float yawDeg, float pitchDeg,
                const std::string& native) {
    if (!Fresh(std::string(), text)) return;
    NativeItem i;
    i.text = NativeClip(native.empty() ? text : native);
    i.kind = g_kind.load(std::memory_order_relaxed);
    i.atMs = GetTickCount64();
    i.body = text;
    i.ms = ms;
    i.yawDeg = yawDeg;
    i.pitchDeg = pitchDeg;
    if (QueueNative(source, i)) return;
    Headset(i);
}

void NoteImage(bool gameplay, bool menu) {
    const bool pinning = g_pinOrdered.load(std::memory_order_relaxed) &&
                         (g_pinCur.id || g_pinWant.load(std::memory_order_relaxed) || g_pinRecord.load(std::memory_order_relaxed));
    if (!g_on.load(std::memory_order_relaxed) && !g_probe.load(std::memory_order_relaxed) && !pinning &&
        g_nativeCode.load(std::memory_order_relaxed) <= 0) {
        return;
    }
    const uintptr_t jin = occupation::JinNow();
    if (jin != g_jin) {
        g_jin = jin;
        if (jin) g_loadSeen.store(true, std::memory_order_relaxed);
        // A load (or the title): the destinations are new objects; ours is found again by its id
        // (a saved follow is adopted or let go through the ini's record), never touched through
        // the old pointer.
        if (g_pinCur.id) {
            std::lock_guard lock(g_countMutex);
            g_dumpLines.push_back(std::string(kTag) + ": pin: a load: " + PinName(g_pinCur.id) +
                                  " is found again by its id (the old destination is not touched)");
        }
        g_pinCur = PinCur{};
        g_pinState.store(0, std::memory_order_relaxed);
        g_pinNext = GetTickCount64() + 3000;
    }
    if (!gameplay || menu || !jin) return;
    const uint64_t now = GetTickCount64();
    std::vector<std::string> lines;
    std::vector<NativeItem> failed;
    PostNative(now, &lines, &failed);
    if (pinning) PinTick(now, &lines);
    if (!lines.empty() || !failed.empty()) {
        std::lock_guard lock(g_countMutex);
        for (std::string& l : lines) g_dumpLines.push_back(std::move(l));
        for (NativeItem& f : failed) g_nativeFailed.push_back(std::move(f));
    }
    if (!g_probe.load(std::memory_order_relaxed)) return;
    if (now < g_nextCount) return;
    g_nextCount = now + kEveryMs;
    CountNow();
}

void ReadSwitch(const std::wstring& dir) {
    bool present = false;
    const std::string text = switches::SwitchText(dir, kSwitch, &present);
    const Settings s = Parse(text, present);
    const uint64_t now = GetTickCount64();
    {
        std::lock_guard lock(g_mu);
        const Settings& o = g_settings;
        const bool changed = !g_settingsRead || s.on != o.on || s.alert != o.alert || s.journal != o.journal ||
                             s.probe != o.probe || s.hud != o.hud || s.map != o.map || s.banner != o.banner ||
                             s.bannerTale != o.bannerTale || s.pin != o.pin || s.unknown != o.unknown;
        if (changed && (present || g_settingsRead)) {
            Log("%s: quests.txt %s%s; %d word(s) not understood", kTag, present ? "" : "(no file) ", Describe(s).c_str(),
                s.unknown);
        }
        g_settingsRead = true;
        g_settings = s;
    }
    g_on.store(s.on, std::memory_order_relaxed);
    g_alert.store(s.on && s.alert, std::memory_order_relaxed);
    g_probe.store(s.probe, std::memory_order_relaxed);
    NativeSwitch(s);
    DrainGame(now);
    if (s.probe || g_hooked.load(std::memory_order_acquire)) ProbeLines(s, now);
    if (s.map && !g_mapSaid) {
        g_mapSaid = true;
        Log("%s: map: the second step (after the probe's run): not built, the game's map is left alone", kTag);
    }
    if (!s.map) g_mapSaid = false;
    std::lock_guard lock(g_mu);
    if (!s.on) {
        HudLocked(s, {});
        PinLocked(s);
        return;
    }
    Listen();
    // The ini, once the mod's save folder is known (and again if it changes).
    const std::wstring folder = modsave::PlayerFolder();
    if (!folder.empty() && folder + kSaveFile != g_savePath) {
        g_savePath = folder + kSaveFile;
        bool there = false;
        const std::string saved = ReadAll(g_savePath, &there);
        int bad = 0;
        g_saved = there ? LoadText(saved, &bad) : Saved{};
        g_savedRead = true;
        Log("%s: tsushimavr_quests.ini %s: war phase %d %s (highest %d), tracked %s, pinned %s (%d line(s) not understood)",
            kTag, there ? "read" : "not there yet", g_saved.phase, PhaseName(g_saved.phase), g_saved.reached,
            g_saved.tracked ? Hex(g_saved.tracked).c_str() : "none",
            g_saved.pinned ? (PinName(g_saved.pinned) + ": let go on the first play if still followed").c_str() : "none", bad);
    }
    // The book: the moves in order, then the record as it is (a load: found again).
    std::vector<tt::Change> moved;
    {
        std::lock_guard ml(g_movedMutex);
        moved.swap(g_moved);
    }
    tt::Book& book = tt::Global();
    const bool load = g_loadSeen.exchange(false, std::memory_order_relaxed);
    if (load) g_quietUntil = now + kLoadQuietMs;
    const bool quiet = now < g_quietUntil;
    for (const tt::Change& c : moved) {
        tt::Place p;
        if (!book.Get(c.id, &p)) continue;
        Tell(g_book.OnMove(c, p, now, quiet), s);
    }
    const uint64_t revision = book.Revision();
    if (load || revision != g_seenRevision || !moved.empty()) {
        g_seenRevision = revision;
        const std::vector<tt::Place> places = book.Snapshot();
        if (load) {
            const std::vector<Event> found = g_book.Rebuild(places, now);
            Log("%s: a load: the quests found again from the territory book (%zu places): %d open", kTag, places.size(),
                g_book.CountOpen());
            Tell(found, s);
        } else {
            Tell(g_book.Sync(places, now, quiet), s);
        }
        if (g_savedRead) PhaseLocked(places, s);
        HudLocked(s, places);
    }
    PinLocked(s);
    // Every 10 s while a quest is open (and whenever the summary changes): what the book holds.
    int raids = 0, forts = 0;
    for (const Quest& q : g_book.All()) {
        if (!Open(q.state)) continue;
        raids += q.kind == Kind::Raid;
        forts += q.kind == Kind::Fortress;
    }
    const Quest* t = g_book.Tracked(g_saved.tracked, false, 0, 0);
    static const char* const kPinStates[] = {"none", "followed", "the player's own track", "not found yet"};
    const int pinState = g_pinState.load(std::memory_order_relaxed);
    const std::string pin = g_pinWant.load(std::memory_order_relaxed) && pinState > 0
                                ? PinName(g_pinShown.load(std::memory_order_relaxed)) + " " + kPinStates[pinState & 3]
                                : std::string(s.pin ? "none" : "no_pin");
    char b[384];
    std::snprintf(b, sizeof(b), "%s: %d open (%d raid(s), %d fortress(es)), %zu in the journal; tracked: %s; war phase %d %s; pin: %s",
                  kTag, raids + forts, raids, forts, g_book.All().size(),
                  t ? (std::string(KindName(t->kind)) + " " + t->place).c_str() : "none", g_saved.phase,
                  PhaseName(g_saved.phase), pin.c_str());
    static uint64_t nextSummary = 0;
    if (std::string(b) != g_lastReport || (raids + forts > 0 && now >= nextSummary)) {
        g_lastReport = b;
        nextSummary = now + kEveryMs;
        Log("%s", b);
    }
}

Journal JournalNow(bool known, float x, float y) {
    Journal j;
    std::lock_guard lock(g_mu);
    j.on = g_settings.on && g_settings.journal;
    j.phase = g_saved.phase;
    j.quests = JournalOrder(g_book.All(), known, x, y);
    const Quest* t = g_book.Tracked(g_saved.tracked, known, x, y);
    j.tracked = t ? Book::Id(*t) : 0;
    return j;
}

bool Track(uint64_t id, std::string* status) {
    std::lock_guard lock(g_mu);
    for (const Quest& q : g_book.All()) {
        if (Book::Id(q) != id) continue;
        if (!Open(q.state)) {
            if (status) *status = "That tale is over.";
            return false;
        }
        const bool clear = g_saved.tracked == id;
        g_saved.tracked = clear ? 0 : id;
        SaveLocked();
        Log("%s: journal: %s %s %s", kTag, KindName(q.kind), q.place.c_str(),
            clear ? "no longer picked (the nearest raid is tracked)" : "picked: tracked");
        const std::string said = clear ? "Tracking the nearest tale." : "Tracking: " + q.place;
        if (status) *status = said;
        // The pin follows the pick now (not at the next switch read): its order and its log line
        // ("pin: follow ..."); the game's waypoint moves when play goes on (the menu pauses it).
        PinLocked(g_settings);
        // The same words on the banners' strip in the ink look (xr/BannerArt.h: the tale's seal);
        // asked from the war table, it waits for the menu to close (xr/DebugPanelLayer.cpp BannerLayer).
        xr::debugpanellayer::ShowBanner(said, kTrackBannerMs, kBannerYawDeg, kBannerPitchDeg, bannerart::Kind::Tale);
        return true;
    }
    if (status) *status = "That tale is gone.";
    return false;
}

namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "quests"; }
    std::wstring_view Switch() const override { return kSwitch; }
    void ReadSwitch(const feature::SwitchView& v) override {
        quests::ReadSwitch(v.Dir());
    }
    void OnImage(const feature::ImageCtx& c) override {
        quests::NoteImage(c.gameplay, c.menu);
    }
    feature::FeatureHealth Health() const override {
        feature::FeatureHealth h;
        h.active = g_on.load(std::memory_order_relaxed);
        return h;
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::quests
