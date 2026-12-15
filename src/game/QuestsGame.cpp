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
constexpr int kMostObjects = 4096;
constexpr size_t kDumpBytes = 0x100;
constexpr int kMostDumps = 4;

// The banners' strip (fortress_react's, the item banner's: ResolveHud.h).
constexpr float kBannerYawDeg = 20.0f;
constexpr float kBannerPitchDeg = -26.0f;
constexpr uint64_t kBannerMs = 5000;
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

safetyhook::InlineHook g_findHook;
std::atomic<bool> g_hooked{false};
std::atomic<bool> g_probe{false};
std::atomic<const HudTable*> g_hud{nullptr};
std::atomic<uint64_t> g_lookups{0};
std::atomic<uint64_t> g_replaced{0};
TextIdSet g_seen;

uintptr_t __fastcall FindDetour(uintptr_t dict, int64_t tbid) {
    g_lookups.fetch_add(1, std::memory_order_relaxed);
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

// The detour, once, when the probe or the hud first wants it. Logged. Control thread.
bool EnsureHook() {
    std::lock_guard lock(g_hookMutex);
    if (g_hookTried) return g_hookTried > 0;
    const uintptr_t base = Base();
    if (!Same(base + kFind, kFindCode, sizeof(kFindCode))) {
        g_hookTried = -1;
        Log("%s: probe: the text lookup Find (+0x%llX) is NOT this build's: not hooked, no text ids logged", kTag,
            static_cast<unsigned long long>(kFind));
        return false;
    }
    g_findHook = safetyhook::create_inline(reinterpret_cast<void*>(base + kFind), reinterpret_cast<void*>(&FindDetour));
    g_hookTried = g_findHook ? 1 : -1;
    g_hooked.store(g_hookTried > 0, std::memory_order_release);
    Log("%s: probe: the text lookup Find(dict, tbid) (+0x%llX) checked and %s (lock-free; each text id logged once, "
        "at most %zu)",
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
            ShowBanner(kTag, banner, kBannerMs, kBannerYawDeg, kBannerPitchDeg);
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
        if (s.alert) ShowBanner(kTag, text, kBannerMs + 2000, kBannerYawDeg, kBannerPitchDeg);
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

}  // namespace

void ShowAlert(const char* source, const std::string& title, const std::string& body, uint64_t ms) {
    (void)source;
    if (!Fresh(title, body)) return;
    xr::debugpanellayer::ShowAlert(title, body, ms);
}

void ShowBanner(const char* source, const std::string& text, uint64_t ms, float yawDeg, float pitchDeg) {
    (void)source;
    if (!Fresh(std::string(), text)) return;
    xr::debugpanellayer::ShowBanner(text, ms, yawDeg, pitchDeg);
}

void NoteImage(bool gameplay, bool menu) {
    if (!g_on.load(std::memory_order_relaxed) && !g_probe.load(std::memory_order_relaxed)) return;
    const uintptr_t jin = occupation::JinNow();
    if (jin != g_jin) {
        g_jin = jin;
        if (jin) g_loadSeen.store(true, std::memory_order_relaxed);
    }
    if (!g_probe.load(std::memory_order_relaxed) || !gameplay || menu) return;
    const uint64_t now = GetTickCount64();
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
                             s.probe != o.probe || s.hud != o.hud || s.map != o.map || s.unknown != o.unknown;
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
    if (s.probe || g_hooked.load(std::memory_order_acquire)) ProbeLines(s, now);
    if (s.map && !g_mapSaid) {
        g_mapSaid = true;
        Log("%s: map: the second step (after the probe's run): not built, the game's map is left alone", kTag);
    }
    if (!s.map) g_mapSaid = false;
    std::lock_guard lock(g_mu);
    if (!s.on) {
        HudLocked(s, {});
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
        Log("%s: tsushimavr_quests.ini %s: war phase %d %s (highest %d), tracked %s (%d line(s) not understood)", kTag,
            there ? "read" : "not there yet", g_saved.phase, PhaseName(g_saved.phase), g_saved.reached,
            g_saved.tracked ? Hex(g_saved.tracked).c_str() : "none", bad);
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
    // Every 10 s while a quest is open (and whenever the summary changes): what the book holds.
    int raids = 0, forts = 0;
    for (const Quest& q : g_book.All()) {
        if (!Open(q.state)) continue;
        raids += q.kind == Kind::Raid;
        forts += q.kind == Kind::Fortress;
    }
    const Quest* t = g_book.Tracked(g_saved.tracked, false, 0, 0);
    char b[256];
    std::snprintf(b, sizeof(b), "%s: %d open (%d raid(s), %d fortress(es)), %zu in the journal; tracked: %s; war phase %d %s",
                  kTag, raids + forts, raids, forts, g_book.All().size(),
                  t ? (std::string(KindName(t->kind)) + " " + t->place).c_str() : "none", g_saved.phase,
                  PhaseName(g_saved.phase));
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
        if (status) *status = clear ? "Tracking the nearest tale." : "Tracking: " + q.place;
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
