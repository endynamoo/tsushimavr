// unlock_fast_travel.txt: every fast-travel location shown discovered, at runtime only
// (FastTravelUnlock.h; docs/FAST-TRAVEL-UNLOCK.md). Static research on build v1053.9.1110.1020:
//
// - The fast-travel gate for a location is +0x962630(dest): 0 when its kind is not a fast-travel
//   kind (byte 0 of the 6-byte rows at +0x121CAD0), 8 when the kind needs discovery (the byte at
//   +0x34EA21D + kind*0x24) and dest+0x248 lacks 0x10, 7 while occupied, else the island check
//   +0x962740(dest) (-1: allowed). TRY_FAST_TRAVEL (+0xCEAC60 -> +0x8E7970) and CAN_FAST_TRAVEL
//   (+0x8EF350) and the map's path (+0x8EF200) all go through it.
// - The marker (+0x963930) draws the level of the highest bit of dest+0x248 (+0x6C5B60): 0x10 is
//   a full, named marker.
// - dest+0x248 is zeroed by the constructors (+0x960140, +0x9602A0) and written only by
//   +0x960960, which the task graph calls when the location's discovery node changes (+0x6C89F3,
//   also on load) and which +0x966160 (the game's ask, from the discovery volumes +0x9612A4 and
//   +0x96246E, the script native +0x9612D0, the completion paths +0x963352 / +0x9633C1 ...) reaches
//   through the graph's queue (+0x6D7C20) when the location has a node (dest+0x1B8). So the graph,
//   not the field, is what the save keeps.
//
// The mod writes the field only, and hooks +0x966160 and +0x960960 so the game always works on
// the real value: the field is put back for the call, the caller's own change goes to the graph
// (FastTravelUnlock.h RealAsk), and the mod's bit is set again after. A real discovery during the
// bout (a discovery volume, or the script native with 0x10) is kept as the game's own.
//
// The story's locks (FastTravelUnlock.h kLocks): the hero's ability getter +0xA6A790
// (movsxd rax, edx; movzx eax, byte [rax+rcx+0x28]; ret) is hooked; for the hero's own set
// ([+0x34DBC30] + 0x4260) and the six lock abilities it answers open while the file is on. The
// bytes themselves (worked out by +0xA72530 from the task layers) are never written.

#include "core/PerfHook.h"  // perf/game-thread
#include "game/FastTravelUnlockGame.h"

#include <windows.h>
#include <intrin.h>

#include <atomic>
#include <cstring>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "game/SaveBackup.h"
#include "core/SwitchFiles.h"
#include "game/FastTravelUnlock.h"
#include "game/ModSaveGame.h"
#include "game/Occupation.h"
#include "game/OccupationGame.h"
#include "game/StoryStamp.h"

namespace tsv::fasttravel {
namespace {

constexpr const wchar_t* kFile = L"unlock_fast_travel.txt";
constexpr uintptr_t kField = 0x248;
constexpr uintptr_t kSetFn = 0x966160;      // the game's ask: (dest, value, flag, reason)
constexpr uintptr_t kApplyFn = 0x960960;    // the graph's write: (dest, value, flag, reason)
constexpr uintptr_t kScriptSet = 0x9612D0;  // the script native: or edx, [rcx+0x248]; jmp kSetFn
constexpr uintptr_t kIslandFn = 0x962740;   // (dest) -> -1 allowed from here
constexpr uintptr_t kRefreshFn = 0x963930;  // (dest): the marker drawn again
constexpr uintptr_t kTravelKinds = 0x121CAD0;  // 6 bytes a kind, byte 0: fast travel allowed
constexpr uintptr_t kKindTable = 0x34EA200;    // 0x24 bytes a kind, +0x1D: needs discovery
constexpr uintptr_t kDiscoveryRet1 = 0x9612A9, kDiscoveryRet2 = 0x962473;  // after the two calls
constexpr uint64_t kWalkMs = 2000, kStatusMs = 10000;
constexpr uintptr_t kAbilityGet = 0xA6A790;  // (ability set, ability) -> its byte
constexpr uintptr_t kLocalHero = 0x34DBC30;  // the hero (+0x962740 reads its abilities so)
constexpr uintptr_t kAbilitySet = 0x4260;    // the hero's ability set; its bytes at +0x28
constexpr uintptr_t kAbilityBytes = 0x28;
constexpr uint8_t kAbilityGetCode[] = {0x48, 0x63, 0xC2, 0x0F, 0xB6, 0x44, 0x08, 0x28, 0xC3};

struct Spot {
    uintptr_t at;
    std::vector<uint8_t> code;
    const char* what;
};

const std::vector<Spot>& Spots() {
    static const std::vector<Spot> all = {
        {kSetFn, {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x48, 0x89, 0x7C, 0x24, 0x20, 0x41,
                  0x56, 0x48, 0x83, 0xEC, 0x30},
         "the discovery ask's start"},
        {0x966181, {0x39, 0x91, 0x48, 0x02, 0x00, 0x00}, "the ask's compare with +0x248"},
        {kApplyFn, {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x20, 0x55, 0x56, 0x41, 0x54, 0x41, 0x56, 0x41, 0x57},
         "the graph's discovery write"},
        {0x96097D, {0x44, 0x8B, 0xB1, 0x48, 0x02, 0x00, 0x00}, "the write's old value"},
        {0x9609A1, {0x89, 0x91, 0x48, 0x02, 0x00, 0x00}, "the write itself"},
        {kScriptSet, {0x0B, 0x91, 0x48, 0x02, 0x00, 0x00, 0xE9, 0x85, 0x4E, 0x00, 0x00}, "the script native's ask"},
        {0x96128B, {0x8B, 0x93, 0x48, 0x02, 0x00, 0x00, 0x49, 0xB9, 0x90, 0x6C, 0xA0, 0xB6, 0x77, 0xAD, 0xBE, 0xFD,
                    0x83, 0xCA, 0x10, 0x45, 0x33, 0xC0, 0x48, 0x8B, 0xCB, 0xE8},
         "the discovery volume's ask"},
        {0x962459, {0x8B, 0x93, 0x48, 0x02, 0x00, 0x00, 0x41, 0xB9, 0x84, 0x01, 0x84, 0x06, 0x83, 0xCA, 0x10, 0x41,
                    0xB0, 0x01, 0x48, 0x8B, 0xCB, 0xE8},
         "the second discovery ask"},
        {kIslandFn, {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x50},
         "the island check"},
        {0x96265C, {0x80, 0xBC, 0x46, 0xD0, 0xCA, 0x21, 0x01, 0x00}, "the gate's travel-kind table"},
        {0x96267B, {0x80, 0xBC, 0x37, 0x1D, 0xA2, 0x4E, 0x03, 0x00}, "the gate's needs-discovery byte"},
        {0x962685, {0xF6, 0x83, 0x48, 0x02, 0x00, 0x00, 0x10}, "the gate's discovered bit"},
        {kRefreshFn, {0x48, 0x8B, 0xC4, 0x53, 0x48, 0x83, 0xEC, 0x40, 0x48, 0x83}, "the marker's refresh"},
    };
    return all;
}

uintptr_t Base() { return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)); }

// --- Guarded memory and calls --------------------------------------------------------------

bool ReadU32(uintptr_t at, uint32_t* out) {
    if (at < 0x10000) return false;
    __try {
        *out = *reinterpret_cast<const volatile uint32_t*>(at);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool WriteU32(uintptr_t at, uint32_t v) {
    if (at < 0x10000) return false;
    __try {
        *reinterpret_cast<volatile uint32_t*>(at) = v;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadU8(uintptr_t at, uint8_t* out) {
    __try {
        *out = *reinterpret_cast<const volatile uint8_t*>(at);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CallIsland(uintptr_t dest, int32_t* out) {
    using Fn = int32_t(__fastcall*)(uintptr_t);
    const Fn fn = reinterpret_cast<Fn>(Base() + kIslandFn);
    __try {
        *out = fn(dest);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void CallRefresh(uintptr_t dest) {
    using Fn = void(__fastcall*)(uintptr_t);
    const Fn fn = reinterpret_cast<Fn>(Base() + kRefreshFn);
    __try {
        fn(dest);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// --- Shared state ----------------------------------------------------------------------------

std::mutex g_mutex;
Settings g_settings;                       // g_mutex
std::vector<std::string> g_lines;          // the game thread's lines (g_mutex)
std::map<uintptr_t, uint32_t> g_shown;     // location -> its real +0x248 (g_mutex)
std::atomic<bool> g_on{false};
std::atomic<int> g_backup{0};              // 0 not asked, 1 asked, 2 done, -1 failed
std::atomic<bool> g_installed{false};
bool g_installTried = false;               // control thread
SafetyHookInline g_setHook, g_applyHook;
SafetyHookMid g_scriptHook;
SafetyHookInline g_abilityHook;
std::atomic<uintptr_t> g_base{0};
std::atomic<bool> g_lockHook{false};        // the getter's hook is in
std::atomic<bool> g_locksOpen{false};       // the getter answers the locks open now
std::atomic<bool> g_islandOpen{false};      // the story stamp's: the two island locks only (AnswerIslandLocks)
std::atomic<bool> g_locksTried{false};      // the getter's hook tried (once a launch)
std::atomic<uint32_t> g_lockAnswers[kLockCount];  // answers the mod changed, per lock
std::atomic<bool> g_lockSaid[kLockCount];         // its first changed answer logged

// The script native's own bits for the ask it is about to make (this thread only).
thread_local uintptr_t t_scriptDest = 0;
thread_local uint32_t t_scriptBits = 0;

void Say(const std::string& line) {
    std::lock_guard lock(g_mutex);
    if (g_lines.size() < 20000) g_lines.push_back(line);
}

// The real value the mod keeps for `dest`, if the field still holds what the mod left there.
// A stale entry (the field changed under us) is dropped.
bool Ours(uintptr_t dest, uint32_t* real) {
    uint32_t now = 0;
    if (!ReadU32(dest + kField, &now)) return false;
    std::lock_guard lock(g_mutex);
    auto it = g_shown.find(dest);
    if (it == g_shown.end()) return false;
    if (!StillOurs(it->second, now)) {
        g_shown.erase(it);
        return false;
    }
    *real = it->second;
    return true;
}

// After the game's call: the field holds the game's real value; show it again, or let go when the
// game itself has it discovered now.
void AfterGame(uintptr_t dest, bool refresh) {
    uint32_t real = 0;
    if (!ReadU32(dest + kField, &real)) return;
    bool gone = false, write = false;
    {
        std::lock_guard lock(g_mutex);
        auto it = g_shown.find(dest);
        if (it == g_shown.end()) return;
        if (StillOurs(it->second, real)) return;  // already shown again (the inner hook)
        if (real & kDiscovered) {
            g_shown.erase(it);
            gone = true;
        } else {
            it->second = real;
            write = true;
        }
    }
    if (write) {
        WriteU32(dest + kField, Shown(real));
        if (refresh) CallRefresh(dest);
    }
    if (gone) {
        char b[160];
        std::snprintf(b, sizeof(b), "fast travel: location %p discovered by the game itself (0x%X): kept as its own",
                      reinterpret_cast<void*>(dest), real);
        Say(b);
    }
}

// +0x966160: the game asks for a discovery change, computed from the field it read.
void __fastcall SetDetour(uintptr_t dest, uint32_t asked, uint8_t flag, uint64_t reason) {
    const uintptr_t ret = reinterpret_cast<uintptr_t>(_ReturnAddress());
    uint32_t intent = 0;
    const uintptr_t base = Base();
    if (ret == base + kDiscoveryRet1 || ret == base + kDiscoveryRet2) intent = kDiscovered;
    if (t_scriptDest == dest) intent |= t_scriptBits;
    t_scriptDest = 0;
    uint32_t real = 0;
    if (!Ours(dest, &real)) {
        g_setHook.call<void>(dest, asked, flag, reason);
        return;
    }
    const uint32_t realAsk = RealAsk(real, Shown(real), asked, intent);
    WriteU32(dest + kField, real);  // the game compares and queues against the real value
    g_setHook.call<void>(dest, realAsk, flag, reason);
    AfterGame(dest, false);
}

// +0x960960: the graph writes a location's discovery (on load and on each change).
void __fastcall ApplyDetour(uintptr_t dest, uint32_t value, uint8_t flag, uint64_t extra) {
    uint32_t real = 0;
    if (!Ours(dest, &real)) {
        g_applyHook.call<void>(dest, value, flag, extra);
        return;
    }
    WriteU32(dest + kField, real);  // its event and marker see the real change
    g_applyHook.call<void>(dest, value, flag, extra);
    AfterGame(dest, true);
}

// +0x9612D0: the script native, before it ORs the field in: its own bits.
void OnScriptSet(safetyhook::Context& ctx) {
    t_scriptDest = ctx.rcx;
    t_scriptBits = static_cast<uint32_t>(ctx.rdx);
}

// +0xA6A790: an ability set's byte. The hero's lock abilities answer open while g_locksOpen.
// The game's getter zero-extends its byte into eax (movzx): so does this.
uint32_t __fastcall AbilityDetour(uintptr_t set, int ability) {
    const uint8_t real = static_cast<uint8_t>(g_abilityHook.unsafe_call<uint32_t>(set, ability));
    const bool all = g_locksOpen.load(std::memory_order_relaxed);
    // The story stamp's (StoryHideGame.cpp): the exile and the Iki intro only.
    const bool island = g_islandOpen.load(std::memory_order_relaxed) &&
                        (ability == kAbilityExileKamiagata || ability == kAbilityIkiIntro);
    if (!all && !island) return real;
    const int i = LockIndex(ability);
    if (i < 0) return real;
    const uintptr_t hero = *reinterpret_cast<const volatile uintptr_t*>(g_base.load(std::memory_order_relaxed) + kLocalHero);
    if (!hero || set != hero + kAbilitySet) return real;
    const uint8_t answer = LockAnswer(true, ability, real);
    if ((answer != 0) == (real != 0)) return real;
    g_lockAnswers[i].fetch_add(1, std::memory_order_relaxed);
    if (!g_lockSaid[i].exchange(true, std::memory_order_relaxed)) {
        char b[220];
        std::snprintf(b, sizeof(b),
                      "fast travel: the story's lock %s (0x%X) is %s by the game: answered %s, so %s is open "
                      "(the first such answer%s)",
                      kLocks[i].name, ability, real ? "HELD" : "NOT held", answer ? "held" : "not held",
                      kLocks[i].what,
                      all ? "; the 10 s line counts them" : "; for the story stamp, story.txt (no exile after the beach)");
        Say(b);
    }
    return answer;
}

// The getter's hook, apart from the discovery hooks (either works without the other).
void InstallLocks() {
    if (g_locksTried.exchange(true, std::memory_order_relaxed)) return;  // once a launch
    const uintptr_t base = Base();
    g_base.store(base, std::memory_order_relaxed);
    if (std::memcmp(reinterpret_cast<const void*>(base + kAbilityGet), kAbilityGetCode, sizeof(kAbilityGetCode)) != 0) {
        Log("fast travel: the code at +0x%X is not the ability getter (another game build?): the story's locks "
            "stay the game's",
            static_cast<unsigned>(kAbilityGet));
        return;
    }
    g_abilityHook =
        safetyhook::create_inline(reinterpret_cast<void*>(base + kAbilityGet), reinterpret_cast<void*>(&AbilityDetour));
    const bool ok = static_cast<bool>(g_abilityHook);
    g_lockHook.store(ok, std::memory_order_release);
    Log("fast travel: the ability getter (+0xA6A790) hook %s",
        ok ? "in: the story's locks can be answered open" : "FAILED: the story's locks stay the game's");
}

// The hero's real lock bytes now, as text ("ExileKamiagata HELD, IkiIntro not, ..."); empty with no hero.
uintptr_t Hero() {
    __try {
        return *reinterpret_cast<const volatile uintptr_t*>(Base() + kLocalHero);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

std::string LockBytes() {
    const uintptr_t hero = Hero();
    if (!hero) return {};
    std::string out;
    for (int i = 0; i < kLockCount; ++i) {
        uint8_t v = 0;
        if (!ReadU8(hero + kAbilitySet + kAbilityBytes + static_cast<uintptr_t>(kLocks[i].ability), &v)) return {};
        out += std::string(out.empty() ? "" : ", ") + kLocks[i].name + (v ? " HELD" : " not held");
    }
    return out;
}

void Install() {
    if (g_installTried) return;
    g_installTried = true;
    InstallLocks();
    const uintptr_t base = Base();
    for (const Spot& s : Spots()) {
        if (std::memcmp(reinterpret_cast<const void*>(base + s.at), s.code.data(), s.code.size()) != 0) {
            Log("fast travel: the code at +0x%X is not %s (another game build?): NOT in", static_cast<unsigned>(s.at),
                s.what);
            return;
        }
    }
    g_setHook = safetyhook::create_inline(reinterpret_cast<void*>(base + kSetFn), reinterpret_cast<void*>(&SetDetour));
    g_applyHook =
        safetyhook::create_inline(reinterpret_cast<void*>(base + kApplyFn), reinterpret_cast<void*>(&ApplyDetour));
    g_scriptHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kScriptSet),
                                          TSV_PERF_MID(OnScriptSet, "FastTravelUnlockGame: OnScriptSet"));
    const bool ok = static_cast<bool>(g_setHook) && static_cast<bool>(g_applyHook) && static_cast<bool>(g_scriptHook);
    if (!ok) {
        g_setHook = {};
        g_applyHook = {};
        g_scriptHook = {};
    }
    g_installed.store(ok, std::memory_order_release);
    Log("fast travel: the discovery hooks (+0x966160, +0x960960, +0x9612D0) %s",
        ok ? "in" : "FAILED: nothing will be shown");
}

// The backup runs on its own thread (src/game/SaveBackup.h: every share flag, 5 attempts over
// about 10 s); after all of them failed it is tried again every 60 s.
savebackup::Job g_backupJob;

void Backup() {
    const int b = g_backup.load(std::memory_order_relaxed);
    if (b != 1 && b != -1) return;
    const std::wstring player = modsave::PlayerFolder();
    if (player.empty()) return;  // the game has not built its save folder yet: asked again
    const int r = g_backupJob.Step(true, modsave::SavesBase(), player, GetTickCount64(), "fast travel",
                                   [](const std::string& line) { Log("%s", line.c_str()); });
    if (r == 0) {
        if (b == -1) g_backup.store(1, std::memory_order_relaxed);  // tried again
        return;
    }
    if (b == (r > 0 ? 2 : -1)) return;
    const std::wstring folder = g_backupJob.Folder();
    Log("fast travel: before the first location is shown: the save folder %ls %s %ls", player.c_str(),
        r > 0 ? "backed up to" : "could NOT be backed up (nothing is shown; tried again in 60 s) to",
        folder.empty() ? L"(no folder: the player's folder is not under the saves)" : folder.c_str());
    g_backup.store(r > 0 ? 2 : -1, std::memory_order_relaxed);
}

// --- The game thread -------------------------------------------------------------------------

uint64_t g_nextWalk = 0, g_nextStatus = 0;
uintptr_t g_jin = 0;
std::string g_lastTally;
std::string g_lastLocks;

void Restore(const char* why) {
    std::map<uintptr_t, uint32_t> shown;
    {
        std::lock_guard lock(g_mutex);
        shown.swap(g_shown);
    }
    int back = 0;
    for (const auto& [dest, real] : shown) {
        uint32_t now = 0;
        if (ReadU32(dest + kField, &now) && StillOurs(real, now) && WriteU32(dest + kField, real)) {
            CallRefresh(dest);
            ++back;
        }
    }
    if (!shown.empty()) {
        Say("fast travel: " + std::string(why) + ": " + std::to_string(back) + " of " + std::to_string(shown.size()) +
            " locations put back to undiscovered");
    }
}

void Walk(const Settings& s) {
    std::vector<occupation::Location> locations;
    int bad = 0;
    // Not ready (a load, the title world): nothing now. Entries of objects that went stay until
    // the hero changes or their field no longer matches (StillOurs): a new object's field is 0
    // after its constructor, which never matches a shown value (it has 0x10).
    if (!occupation::ReadLocations(&locations, &bad)) return;
    if (occupation::LayoutLooksWrong(static_cast<int>(locations.size()) - bad, bad)) {
        Say("fast travel: NOT done: " + std::to_string(bad) + " of " + std::to_string(locations.size()) +
            " locations do not read as this build's");
        return;
    }
    const uintptr_t base = Base();
    Tally tally;
    std::vector<std::string> said;
    for (const occupation::Location& l : locations) {
        uint8_t travel = 0, gate = 0;
        const bool inRange = l.kind >= 0 && l.kind < kKinds;
        if (inRange) {
            ReadU8(base + kTravelKinds + static_cast<uintptr_t>(l.kind) * 6, &travel);
            ReadU8(base + kKindTable + static_cast<uintptr_t>(l.kind) * 0x24 + 0x1D, &gate);
        }
        uint32_t real = l.discovery;
        bool already = false;
        {
            std::lock_guard lock(g_mutex);
            auto it = g_shown.find(l.ptr);
            if (it != g_shown.end()) {
                if (StillOurs(it->second, l.discovery)) {
                    real = it->second;
                    already = true;
                } else {
                    g_shown.erase(it);
                }
            }
        }
        int32_t island = -1;
        Pick p = Choose(s, l.kind, travel != 0, gate != 0, real, -1);
        if (p == Pick::Show && !already && !CallIsland(l.ptr, &island)) island = -2;
        if (p == Pick::Show && !already) p = Choose(s, l.kind, travel != 0, gate != 0, real, island);
        tally.Add(p, l.kind);
        if (p != Pick::Show || already || s.dry) {
            if (p == Pick::Show && s.dry && !already) {
                char b[200];
                std::snprintf(b, sizeof(b), "fast travel: dry: would show %s label %s at (%.0f, %.0f, %.0f)",
                              fortress::KindName(l.kind), occupation::IdText(l.label).c_str(), l.pos[0], l.pos[1],
                              l.pos[2]);
                said.push_back(b);
            }
            continue;
        }
        {
            std::lock_guard lock(g_mutex);
            g_shown[l.ptr] = real;
        }
        if (!WriteU32(l.ptr + kField, Shown(real))) {
            std::lock_guard lock(g_mutex);
            g_shown.erase(l.ptr);
            continue;
        }
        CallRefresh(l.ptr);
        char b[200];
        std::snprintf(b, sizeof(b), "fast travel: shown %s label %s at (%.0f, %.0f, %.0f) (was 0x%X)",
                      fortress::KindName(l.kind), occupation::IdText(l.label).c_str(), l.pos[0], l.pos[1], l.pos[2],
                      real);
        said.push_back(b);
    }
    const std::string line = TallyLine(tally);
    if (!said.empty() || line != g_lastTally) {
        for (const std::string& b : said) Say(b);
        Say("fast travel: walk of " + std::to_string(tally.Total()) + " locations: " + line);
        g_lastTally = line;
    }
}

}  // namespace

void ReadSwitch(const std::wstring& dir) {
    static std::string lastText = "?";
    static bool lastOn = false;
    bool on = false;
    const std::string text = switches::SwitchText(dir, kFile, &on);
    if (text != lastText || on != lastOn) {
        int bad = 0;
        Settings s = Parse(text, on, &bad);
        if (on || lastOn) Log("fast travel: unlock_fast_travel.txt %s (%d words not understood)", Describe(s).c_str(), bad);
        if (s.on && !s.dry) {
            Install();
            if (g_backup.load(std::memory_order_relaxed) == 0) g_backup.store(1, std::memory_order_relaxed);
        }
        {
            std::lock_guard lock(g_mutex);
            g_settings = s;
        }
        g_on.store(s.on, std::memory_order_relaxed);
        lastText = text;
        lastOn = on;
    }
    Backup();
    {
        bool want = false;
        {
            std::lock_guard lock(g_mutex);
            want = g_settings.on && !g_settings.dry && g_settings.locks;
        }
        const bool ready = g_lockHook.load(std::memory_order_acquire) && g_backup.load(std::memory_order_relaxed) == 2;
        const bool open = want && ready;
        if (open != g_locksOpen.exchange(open, std::memory_order_relaxed)) {
            for (auto& said : g_lockSaid) said.store(false, std::memory_order_relaxed);
            Log("fast travel: the story's locks (exile, Iki intro, fast travel, the horse's call, riding, the horse "
                "coming) %s",
                open ? "answered OPEN for the hero from now (a runtime answer: no task asked, nothing written)"
                     : "the game's own again");
        }
    }
    std::vector<std::string> lines;
    {
        std::lock_guard lock(g_mutex);
        lines.swap(g_lines);
    }
    for (const std::string& l : lines) Log("%s", l.c_str());
}

void NoteImage(bool gameplay, bool menu) {
    const bool on = g_on.load(std::memory_order_relaxed);
    bool any = false;
    {
        std::lock_guard lock(g_mutex);
        any = !g_shown.empty();
    }
    if (!on && !any) return;
    Settings s;
    {
        std::lock_guard lock(g_mutex);
        s = g_settings;
    }
    if (!s.on || s.dry) {
        if (any) Restore(!s.on ? "unlock_fast_travel.txt off" : "dry");
        if (!s.on) return;
    }
    // A new hero: a load. The old locations are gone; nothing of theirs is written.
    const uintptr_t jin = occupation::JinNow();
    if (jin && jin != g_jin) {
        const bool load = g_jin != 0;
        g_jin = jin;
        std::lock_guard lock(g_mutex);
        if (load && !g_shown.empty()) {
            g_lines.push_back("fast travel: a load: " + std::to_string(g_shown.size()) +
                              " shown locations forgotten (new objects); shown again at the next walk");
            g_shown.clear();
        }
    }
    const uint64_t now = GetTickCount64();
    if (!gameplay || menu) return;
    if (!s.dry && (!g_installed.load(std::memory_order_acquire) || g_backup.load(std::memory_order_relaxed) != 2)) {
        if (now >= g_nextStatus) {
            g_nextStatus = now + kStatusMs;
            Say(std::string("fast travel: waiting: ") +
                (!g_installed.load(std::memory_order_acquire) ? "the hooks are not in" : "the save's backup"));
        }
        return;
    }
    if (now >= g_nextWalk) {
        g_nextWalk = now + kWalkMs;
        const std::string bytes = LockBytes();
        if (!bytes.empty() && bytes != g_lastLocks) {
            g_lastLocks = bytes;
            Say("fast travel: the hero's story locks as the game holds them: " + bytes +
                (g_locksOpen.load(std::memory_order_relaxed) ? " (answered open by the mod)"
                                                               : s.locks ? " (not answered yet: the hook or the backup)"
                                                                         : " (kept: keep_locks)"));
        }
        Walk(s);
    }
    if (now >= g_nextStatus) {
        g_nextStatus = now + kStatusMs;
        size_t n = 0;
        {
            std::lock_guard lock(g_mutex);
            n = g_shown.size();
        }
        std::string answers;
        for (int i = 0; i < kLockCount; ++i) {
            const uint32_t k = g_lockAnswers[i].load(std::memory_order_relaxed);
            if (k) answers += std::string(answers.empty() ? "" : ", ") + kLocks[i].name + " " + std::to_string(k);
        }
        Say("fast travel: 10 s: " + std::to_string(n) + " locations shown discovered by the mod" +
            (s.dry ? " (dry)" : "") + "; last walk: " + (g_lastTally.empty() ? "none yet" : g_lastTally) +
            "; the story's locks " + (g_locksOpen.load(std::memory_order_relaxed) ? "open" : "the game's") +
            ", answers changed so far: " + (answers.empty() ? "none" : answers));
    }
}

bool AnswerIslandLocks(bool open) {
    if (open) InstallLocks();
    const bool in = g_lockHook.load(std::memory_order_acquire);
    if (open != g_islandOpen.exchange(open && in, std::memory_order_relaxed)) {
        // The next answer that differs from the game's says so again.
        for (int i = 0; i < kLockCount; ++i) {
            if (kLocks[i].ability == kAbilityExileKamiagata || kLocks[i].ability == kAbilityIkiIntro) {
                g_lockSaid[i].store(false, std::memory_order_relaxed);
            }
        }
    }
    return !open || in;
}

std::string StoryLocksNow() { return LockBytes(); }

}  // namespace tsv::fasttravel
