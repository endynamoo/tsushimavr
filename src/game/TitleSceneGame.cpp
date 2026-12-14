#include "game/TitleSceneGame.h"
#include "core/PerfHook.h"  // perf/game-thread
#include "core/SwitchFiles.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "game/CameraProbe.h"
#include "game/GamePiecesGame.h"
#include "game/TitleScene.h"

namespace tsv::titlescene {
namespace {

// --- The code the hooks rely on (docs/MAIN-MENU.md, "The Legends scene behind the title") --

// RequestWarp(game, request, params) +0x918350: its first instructions. The mid hook sits on
// its first byte: rcx the game, rdx the request, r8 the params, [rsp] the return address.
constexpr uintptr_t kRequestWarpAt = 0x918350;
constexpr uint8_t kRequestWarpCode[] = {
    0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC,
    0x20, 0x83, 0xB9, 0xA0, 0x00, 0x00, 0x00, 0x00, 0x49, 0x8B, 0xD8, 0x48, 0x8B, 0xF2};

// WarpForTitleWorld (+0x50FB20): the world from +0x1CF5280 into the request's +0x108 (here
// [rbp + 0x78]), the params at rsp + 0x30 with the flags 0x200303 at +0x20, then the call to
// RequestWarp, which returns to +0x50FC9B.
constexpr uintptr_t kTitleCallFrom = 0x50FC52;
constexpr uint8_t kTitleCallCode[] = {
    0x48, 0x8B, 0x05, 0x27, 0x56, 0x7E, 0x01, 0x4C, 0x8D, 0x44, 0x24, 0x30, 0x66, 0x0F, 0x6F,
    0x0D, 0x7A, 0xD6, 0xC1, 0x00, 0x48, 0x8D, 0x54, 0x24, 0x70, 0x48, 0x89, 0x45, 0x78, 0x0F,
    0x57, 0xC0, 0x33, 0xC0, 0x48, 0xC7, 0x44, 0x24, 0x50, 0x03, 0x03, 0x20, 0x00, 0x48, 0x8B,
    0xCE, 0x48, 0x89, 0x44, 0x24, 0x30, 0xF3, 0x0F, 0x7F, 0x44, 0x24, 0x38, 0x44, 0x88, 0x74,
    0x24, 0x48, 0xF3, 0x0F, 0x7F, 0x4C, 0x24, 0x58, 0xE8, 0xB5, 0x86, 0x40, 0x00};
constexpr uintptr_t kTitleCallReturn = 0x50FC9B;

// SetWorldName's end (+0x59C210, called by the warp's LoadWorld at +0x91ABF0): an empty name
// stores -1, else the name's hash (+0x4E0870) goes to [game + 0x1E9C8] at +0x59C275. The mid
// hook sits on that store: rax the hash, rbx the game, rdi the name's slot.
constexpr uintptr_t kSetHashFrom = 0x59C24E;
constexpr uint8_t kSetHashCode[] = {
    0x48, 0x8B, 0x0F, 0x48, 0x83, 0xC1, 0x04, 0x80, 0x39, 0x00, 0x75, 0x16, 0x48, 0xC7, 0x83,
    0xC8, 0xE9, 0x01, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0x48, 0x8B, 0x5C, 0x24, 0x30, 0x48, 0x83,
    0xC4, 0x20, 0x5F, 0xC3, 0xE8, 0xFB, 0x45, 0xF4, 0xFF, 0x48, 0x89, 0x83, 0xC8, 0xE9, 0x01,
    0x00, 0x48, 0x8B, 0x5C, 0x24, 0x30, 0x48, 0x83, 0xC4, 0x20, 0x5F, 0xC3};
constexpr uintptr_t kSetHashAt = 0x59C275;
constexpr uintptr_t kGameWorldHash = 0x1E9C8;
constexpr uintptr_t kGameWorldName = 0x1E988;

// The warp's state setter (+0x91A3A0, warp in rcx, the new state in edx; the state at +0x208).
constexpr uintptr_t kSetStateAt = 0x91A3A0;
constexpr uint8_t kSetStateCode[] = {
    0x4C, 0x8B, 0xDC, 0x55, 0x56, 0x41, 0x57, 0x49, 0x8D, 0x6B, 0xC8, 0x48, 0x81, 0xEC, 0x20, 0x01,
    0x00, 0x00, 0x48, 0x8B, 0x05, 0x67, 0x2F, 0x08, 0x01, 0x48, 0x33, 0xC4, 0x48, 0x89, 0x45, 0x00,
    0x8B, 0x81, 0x08, 0x02, 0x00, 0x00, 0x44, 0x8B, 0xFA, 0x48, 0x8B, 0xF1, 0x3B, 0xD0};

// +0x923B70 AddMissionPath(request, path, value): pushes a 0x38-byte path to the request's
// +0x118 list (+0x923D70, the game's allocator), copies `count` hashes and the count, stores
// the value at +0x30. The whole function is checked.
constexpr uintptr_t kAddPathAt = 0x923B70;
constexpr uint8_t kAddPathCode[] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x81, 0xC1, 0x18, 0x01, 0x00,
    0x00, 0x41, 0x8B, 0xF8, 0x48, 0x8B, 0xDA, 0xE8, 0xE4, 0x01, 0x00, 0x00, 0x4C, 0x8B, 0xD0, 0x48,
    0x63, 0x43, 0x28, 0x4C, 0x3B, 0xD3, 0x74, 0x29, 0x41, 0x89, 0x42, 0x28, 0x4C, 0x8B, 0xC8, 0x85,
    0xC0, 0x7E, 0x1E, 0x49, 0x8B, 0xCA, 0x49, 0x2B, 0xDA, 0x0F, 0x1F, 0x80, 0x00, 0x00, 0x00, 0x00,
    0x48, 0x8B, 0x04, 0x0B, 0x48, 0x89, 0x01, 0x48, 0x8D, 0x49, 0x08, 0x49, 0x83, 0xE9, 0x01, 0x75,
    0xEF, 0x48, 0x8B, 0x5C, 0x24, 0x30, 0x41, 0x89, 0x7A, 0x30, 0x48, 0x83, 0xC4, 0x20, 0x5F, 0xC3};
using AddPathFn = void*(__fastcall*)(void* request, const Path* path, int value);

// Legends' own warp (+0x864B30) does what the swap does: "tsu" (lea rdx, [+0x112ED28]), the
// two hashes (movabs rcx, ...), then AddMissionPath(request at rbp - 0x20, the path at
// rsp + 0x70, 1), and its flags (or r15d, 0x6622011).
struct Piece {
    uintptr_t at;
    uint8_t code[20];
    size_t n;
};
constexpr Piece kLegendsPieces[] = {
    {0x864C03, {0x48, 0x8D, 0x15, 0x1E, 0xA1, 0x8C, 0x00}, 7},
    {0x864D14, {0x48, 0xB9, 0x5D, 0x4F, 0x37, 0x4A, 0xF0, 0xE9, 0x85, 0x10}, 10},
    {0x864D57, {0x48, 0xB9, 0x44, 0x0D, 0x49, 0x30, 0x1E, 0x01, 0x00, 0x00}, 10},
    {0x864DF2, {0x41, 0xB8, 0x01, 0x00, 0x00, 0x00, 0x48, 0x8D, 0x54, 0x24, 0x70, 0x48, 0x8D,
                0x4D, 0xE0, 0xE8, 0x6A, 0xED, 0x0B, 0x00}, 20},
    {0x864E06, {0x41, 0x81, 0xCF, 0x11, 0x20, 0x62, 0x06}, 7},
};

// The two world names, the game's static refcounted strings (refcount 0: never counted,
// never freed), text at +4.
constexpr uintptr_t kTitleLiteral = 0x112D2A8;
constexpr uint8_t kTitleLiteralCode[] = {0, 0, 0, 0, 'g', 'h', 'o', 's', 't', '_', 't', 'i', 't', 'l', 'e', 0};
constexpr uintptr_t kIslandLiteral = 0x112ED28;
constexpr uint8_t kIslandLiteralCode[] = {0, 0, 0, 0, 't', 's', 'u', 0};

// The game object (as TitleBackgroundGame.cpp): IsTitleWorld's caller at +0x659EF9,
// lea rcx, [rip + rel32]; call +0x50FD50.
constexpr uintptr_t kIsTitleAt = 0x50FD50;
constexpr uintptr_t kGameLeaAt = 0x659EF9;

// What the probe also reads, from the clean-room facts (captures/GOTVR-RESEARCH-2026-12-06.md
// section 2 and 3; facts only, each found here first): the world-mode byte (game +0x80F09: 0 no
// world, 1 loading, 2 a 3D world; its getter +0x5A05B0), the full-screen fade (RGBA, its alpha
// at +0xC; the warp hands it to the fader at +0x91BC97, and the pass-65 draw +0x728500 reads the
// alpha), and the current skippable-scene slot (a u64 global the scene registration stores at
// +0x9D3474, 0 when none).
enum FactId : int { kFactWorldMode, kFactFade, kFactFadeAlpha, kFactScene, kFactCount };
const pieces::Piece kFacts[kFactCount] = {
    {"the world-mode byte (+0x80F09)", 0x5A05B0, "0F B6 81 09 0F 08 00 C3"},
    {"the full-screen fade", 0x91BC90,
     "83 A3 28 02 00 00 BF 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8D 0D", 7, 3, 7, 0x14AFF80},
    {"the fade's alpha (+0xC)", 0x728535, "80 7B 10 00 75 1B 0F 10 33 0F 28 C6 0F C6 C6 FF"},
    {"the skippable-scene slot", 0x9D3470, "48 83 EC 38 48 89 0D ?? ?? ?? ?? 48 8B 0D", 4, 3, 7,
     0x34EE7E0},
};
// The lobby report's globals (docs/INGAME-LOBBY.md), each read through an instruction that
// uses it, so another build finds it or leaves it "?": the local hero (Signatures.h LocalHero),
// the inventory bank byte (+0x59A960: cmp byte [+0x1D865F8], 1; sete al; ret), the session state
// the warp's WaitForNetConnection tests (+0x91BD3A: mov edx, [+0x3496740]) and the state the
// Legends entry gate wants at 6 (+0x54509F: mov esi, [+0x34CBB70]; else "Legends mode
// unavailable ... boot to title"). Read only.
enum LobbyId : int { kLobbyHero, kLobbyBank, kLobbySession, kLobbyGate, kLobbyCount };
const pieces::Piece kLobbyPieces[kLobbyCount] = {
    {"the local hero", 0x4E470F, "48 8B 15 ?? ?? ?? ?? 48 3B F2 74", 0, 3, 7, 0x34DBC30},
    {"the inventory bank byte", 0x59A960, "80 3D ?? ?? ?? ?? 01 0F 94 C0 C3", 0, 2, 7, 0x1D865F8},
    {"the session state", 0x91BD3A, "8B 15 ?? ?? ?? ?? 33 ED 89 6C 24 78", 0, 2, 6, 0x3496740},
    {"the Legends entry gate's state", 0x54509F, "8B 35 ?? ?? ?? ?? 48 8B FA 48 8B D9 83 FE 06", 0, 2, 6,
     0x34CBB70},
};
pieces::Found g_lobby[kLobbyCount];
constexpr uintptr_t kHeroPos = 0x120;  // the hero's place (MoveSolve.h kPos)

constexpr uintptr_t kWorldModeAt = 0x80F09;
constexpr uintptr_t kFadeAlphaAt = 0xC;
pieces::Found g_facts[kFactCount];

constexpr int kLineBudget = 240;  // the probe's lines a launch
constexpr int kTracked = 6;       // warps whose states are followed at once

uintptr_t Base() { return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)); }

bool Copy(uintptr_t from, void* to, size_t bytes) {
    if (from < 0x10000) return false;
    __try {
        std::memcpy(to, reinterpret_cast<const void*>(from), bytes);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Put(uintptr_t to, const void* from, size_t bytes) {
    if (to < 0x10000) return false;
    __try {
        std::memcpy(reinterpret_cast<void*>(to), from, bytes);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Same(uintptr_t rva, const uint8_t* bytes, size_t n) {
    uint8_t now[128] = {};
    return n <= sizeof(now) && Copy(Base() + rva, now, n) && std::memcmp(now, bytes, n) == 0;
}

template <typename T>
T Read(uintptr_t p, T fallback = T{}) {
    T v{};
    return Copy(p, &v, sizeof(v)) ? v : fallback;
}

uintptr_t GameObject() {
    uint8_t code[12] = {};
    if (!Copy(Base() + kGameLeaAt, code, sizeof(code))) return 0;
    if (code[0] != 0x48 || code[1] != 0x8D || code[2] != 0x0D || code[7] != 0xE8) return 0;
    int32_t lea = 0, call = 0;
    std::memcpy(&lea, code + 3, sizeof(lea));
    std::memcpy(&call, code + 8, sizeof(call));
    if (kGameLeaAt + 12 + static_cast<intptr_t>(call) != kIsTitleAt) return 0;
    return Base() + kGameLeaAt + 7 + static_cast<intptr_t>(lea);
}

// A refcounted string's text (pointer to {count, text}), printable, up to 63 characters.
std::string Text(uintptr_t str) {
    char buf[64] = {};
    if (!str || !Copy(str + 4, buf, sizeof(buf) - 1)) return "?";
    std::string out;
    for (char c : buf) {
        if (!c) break;
        out += (c >= 32 && c < 127) ? c : '?';
    }
    return out;
}

std::string Hex(uint64_t v) {
    char buf[24];
    std::snprintf(buf, sizeof(buf), "0x%llX", static_cast<unsigned long long>(v));
    return buf;
}

std::string HashText(uint64_t hash) {
    const char* name = KnownName(hash);
    return name ? std::string(name) : Hex(hash);
}

std::string RvaText(uintptr_t p) {
    const uintptr_t base = Base();
    return p >= base && p - base < 0x10000000 ? "+" + Hex(p - base) : Hex(p);
}

// The mission paths of a request, as "{m_lm_menu > t_menu}".
std::string Paths(uintptr_t list, int count) {
    if (count <= 0) return "none";
    if (count > 8) return std::to_string(count) + " (too many to list)";
    std::string out;
    for (int i = 0; i < count; ++i) {
        Path p{};
        if (!Copy(list + i * kPathSize, &p, sizeof(p))) return out + "{unreadable}";
        out += "{";
        for (int k = 0; k < p.count && k < kPathHashes; ++k) {
            if (k) out += " > ";
            out += HashText(p.hashes[k]);
        }
        out += "}";
        if (p.value != 1) out += "=" + Hex(p.value & 0xFFFFFFFFull);
    }
    return out;
}

Settings g_settings;
std::atomic<bool> g_checked{false};   // every check for the mode passed
std::atomic<bool> g_logAll{false};    // probe: every request, world and warp's states
std::atomic<uintptr_t> g_game{0};
safetyhook::MidHook g_warpHook, g_hashHook, g_stateHook;

std::mutex g_mutex;                   // the history and the tracked warps
History g_history;
std::atomic<bool> g_swapPending{false};    // a swapped title warp has not loaded its world yet
std::atomic<bool> g_islandIsTitle{false};  // the island is up, stored as the title
std::atomic<bool> g_leftTitle{false};      // a warp that is not the title's was asked since
uint64_t g_islandLoadedAt = 0;             // GetTickCount64 when it loaded (0: not since)
std::atomic<int> g_lines{0};
std::atomic<uint64_t> g_worldAt{0};        // GetTickCount64 when the last world loaded (lobby report)

struct Tracked {
    uintptr_t warp = 0;
    uint64_t since = 0;
    uint64_t stateAt = 0;  // when the last state began (its time is added when it ends)
    std::string states;
};

// A state that lasted this long gets its time in the chain ("LoadWorld 1.84 s"): where a warp's
// seconds go (captures/SEAMLESS-FAST-2026-12-08.md).
constexpr uint64_t kStateTimeMs = 100;
Tracked g_tracked[kTracked];

bool Budget() { return g_lines.fetch_add(1, std::memory_order_relaxed) < kLineBudget; }

double SinceLaunch() {
    FILETIME created{}, exited{}, kernel{}, user{}, now{};
    if (!GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user)) return -1.0;
    GetSystemTimeAsFileTime(&now);
    const auto ticks = [](const FILETIME& t) {
        return (static_cast<uint64_t>(t.dwHighDateTime) << 32) | t.dwLowDateTime;
    };
    return static_cast<double>(ticks(now) - ticks(created)) / 1.0e7;
}

// The research's facts now: "world mode 2, fade alpha 0.000, scene slot none".
std::string Facts() {
    const uintptr_t game = g_game.load(std::memory_order_relaxed);
    char mode[16] = "?", alpha[16] = "?", scene[32] = "?";
    if (game && g_facts[kFactWorldMode].ok(kFacts[kFactWorldMode])) {
        std::snprintf(mode, sizeof(mode), "%u", static_cast<unsigned>(Read<uint8_t>(game + kWorldModeAt, 0xFF)));
    }
    if (g_facts[kFactFade].ok(kFacts[kFactFade]) && g_facts[kFactFadeAlpha].ok(kFacts[kFactFadeAlpha])) {
        std::snprintf(alpha, sizeof(alpha), "%.3f",
                      Read<float>(Base() + g_facts[kFactFade].data + kFadeAlphaAt, -1.0f));
    }
    if (g_facts[kFactScene].ok(kFacts[kFactScene])) {
        const uintptr_t slot = Read<uintptr_t>(Base() + g_facts[kFactScene].data);
        if (slot) {
            std::snprintf(scene, sizeof(scene), "%s", RvaText(slot).c_str());
        } else {
            std::snprintf(scene, sizeof(scene), "none");
        }
    }
    return std::string("world mode ") + mode + ", fade alpha " + alpha + ", skippable scene " + scene;
}

// The world loaded now, as the game object holds it.
std::string CurrentWorld() {
    const uintptr_t game = g_game.load(std::memory_order_relaxed);
    if (!game) return "?";
    const uintptr_t name = Read<uintptr_t>(game + kGameWorldName);
    const uint64_t hash = Read<uint64_t>(game + kGameWorldHash, ~0ull);
    return "\"" + Text(name) + "\" (hash " + HashText(hash) + ")";
}

// --- The hooks ---------------------------------------------------------------------------------

void OnRequestWarp(safetyhook::Context& ctx) {
    const uintptr_t req = ctx.rdx;
    const uintptr_t params = ctx.r8;
    const uintptr_t ret = Read<uintptr_t>(ctx.rsp);
    const uintptr_t world = Read<uintptr_t>(req + kReqWorld);
    const uintptr_t package = Read<uintptr_t>(req + kReqPackage);
    const uintptr_t pathList = Read<uintptr_t>(req + kReqPaths);

    Request r;
    r.fromTitle = ret == Base() + kTitleCallReturn;
    r.worldIsTitle = world == Base() + kTitleLiteral && Text(world) == "ghost_title";
    r.worldStatic = Read<int32_t>(world, -1) == 0;
    r.paths = Read<int32_t>(req + kReqPathCount, -1);
    r.flags = params ? Read<uint32_t>(params + kParamFlags) : 0;

    const bool all = g_logAll.load(std::memory_order_relaxed);
    if ((all || r.fromTitle) && Budget()) {
        Log("title scene: warp asked by %s%s at %.1f s: world \"%s\" (%s, refcount %d), package "
            "\"%s\", mission paths %s, other list %d, checkpoint %d, flags 0x%X, +0x24 0x%X, "
            "byte %u; the world now %s; %s",
            RvaText(ret).c_str(), r.fromTitle ? " (WarpForTitleWorld)" : "", SinceLaunch(),
            Text(world).c_str(), RvaText(world).c_str(), Read<int32_t>(world, -1),
            Text(package).c_str(), Paths(pathList, r.paths).c_str(),
            Read<int32_t>(req + kReqSpawnCount, -1), Read<int32_t>(req + kReqCheckpoint, -1),
            r.flags, params ? Read<uint32_t>(params + kParamExtra) : 0u,
            params ? static_cast<unsigned>(Read<uint8_t>(params + kParamByte)) : 0u,
            CurrentWorld().c_str(), Facts().c_str());
    }

    if (!r.fromTitle) {
        // Any other warp leaves the title (Continue, Load, New Game, Legends): a swapped
        // warp not yet loaded is no longer the title's, and the island gets its own hash
        // back when this warp reaches LoadWorld.
        g_swapPending.store(false, std::memory_order_relaxed);
        if (g_islandIsTitle.load(std::memory_order_relaxed) &&
            !g_leftTitle.exchange(true, std::memory_order_relaxed) && Budget()) {
            Log("title scene: a warp that is not the title's (asked by %s): the island gets its "
                "own hash back at that warp's LoadWorld", RvaText(ret).c_str());
        }
        return;
    }

    std::lock_guard lock(g_mutex);
    if (g_islandLoadedAt) {
        const long long since = static_cast<long long>(GetTickCount64() - g_islandLoadedAt);
        g_islandLoadedAt = 0;
        if (!g_history.bounced && Bounced(g_settings, since)) {
            g_history.bounced = true;
            Log("title scene: the title was asked again %.1f s after the swapped scene loaded "
                "(within bounce %d s): it bounced; ghost_title for the rest of this launch",
                since / 1000.0, g_settings.bounceS);
        }
    }
    const Decision d = Decide(g_settings, g_checked.load(std::memory_order_relaxed), r, g_history);
    if (d.act == Act::None) {
        if (ChangesScene(g_settings.mode)) {
            Log("title scene: the title's warp is left as the game made it (ghost_title): %s",
                d.why);
        }
        return;
    }

    // The mission path first, with the game's own function, as +0x864B30 does; then it is
    // read back. Only then the world and the flags.
    const Path path = MenuPath();
    reinterpret_cast<AddPathFn>(Base() + kAddPathAt)(reinterpret_cast<void*>(req), &path, 1);
    const int count = Read<int32_t>(req + kReqPathCount, -1);
    const uintptr_t list = Read<uintptr_t>(req + kReqPaths);
    Path added{};
    const bool pathOk = count == 1 && Copy(list, &added, sizeof(added)) && added.count == 2 &&
                        added.hashes[0] == kMenuMissionHash && added.hashes[1] == kMenuTaskHash;
    if (!pathOk) {
        Log("title scene: the mission path did not read back (count %d): the world and the flags "
            "are left as the game made them", count);
        return;
    }
    ++g_history.swaps;
    if (d.act == Act::Mission) {
        Log("title scene: MISSION (%d of %d this launch): the title's warp keeps ghost_title and "
            "gets Legends' menu mission %s", g_history.swaps, g_settings.tries,
            Paths(list, count).c_str());
        return;
    }
    const uintptr_t island = Base() + kIslandLiteral;
    if (!Put(req + kReqWorld, &island, sizeof(island)) ||
        !Put(params + kParamFlags, &d.flags, sizeof(d.flags))) {
        Log("title scene: the request could not be written: left as it is (with the mission path)");
        return;
    }
    g_swapPending.store(true, std::memory_order_relaxed);
    Log("title scene: LEGENDS (%d of %d this launch): the title's warp goes to \"%s\" with "
        "Legends' menu mission %s, flags 0x%X -> 0x%X (%s); the island will be stored as the "
        "title when it loads", g_history.swaps, g_settings.tries, Text(island).c_str(),
        Paths(list, count).c_str(), r.flags, d.flags, FlagsName(g_settings.flags));
}

void OnWorldHash(safetyhook::Context& ctx) {
    const uint64_t computed = ctx.rax;
    g_worldAt.store(GetTickCount64(), std::memory_order_relaxed);
    const bool pending = g_swapPending.exchange(false, std::memory_order_relaxed);
    const uint64_t stored = StoredHash(computed, pending);
    const std::string name = Text(Read<uintptr_t>(ctx.rdi));
    if (stored != computed) {
        ctx.rax = stored;
        g_islandIsTitle.store(true, std::memory_order_relaxed);
        g_leftTitle.store(false, std::memory_order_relaxed);
        {
            std::lock_guard lock(g_mutex);
            g_islandLoadedAt = GetTickCount64();
        }
        Log("title scene: the island \"%s\" is loaded as the title at %.1f s since the launch "
            "(its hash stored as ghost_title's: the game's title checks and the mod's say "
            "title)", name.c_str(), SinceLaunch());
        return;
    }
    if (pending && Budget()) {
        Log("title scene: the swapped warp loaded \"%s\" (hash %s), not the island: nothing stored",
            name.c_str(), HashText(computed).c_str());
    }
    if (g_islandIsTitle.exchange(false, std::memory_order_relaxed) && Budget()) {
        Log("title scene: the island is no longer the title (the world \"%s\" is loaded)",
            name.c_str());
    }
    if (g_logAll.load(std::memory_order_relaxed) && Budget()) {
        Log("title scene: the world \"%s\" is loaded at %.1f s (hash %s); %s", name.c_str(),
            SinceLaunch(), HashText(computed).c_str(), Facts().c_str());
    }
}

void OnSetState(safetyhook::Context& ctx) {
    const uintptr_t warp = ctx.rcx;
    const int state = static_cast<int>(ctx.rdx & 0xFFFFFFFFu);
    const uintptr_t game = g_game.load(std::memory_order_relaxed);
    if (game && g_islandIsTitle.load(std::memory_order_relaxed)) {
        const uint64_t now = Read<uint64_t>(game + kGameWorldHash);
        if (GiveBack(true, g_leftTitle.load(std::memory_order_relaxed), state, now)) {
            const uint64_t own = kIslandHash;
            if (Put(game + kGameWorldHash, &own, sizeof(own))) {
                g_islandIsTitle.store(false, std::memory_order_relaxed);
                Log("title scene: the island has its own hash back (the next warp is at %s): "
                    "the game is out of the title", StateName(state));
            }
        }
    }
    if (!g_logAll.load(std::memory_order_relaxed)) return;
    const int was = Read<int32_t>(warp + kWarpState, -1);
    if (state == was) return;
    std::lock_guard lock(g_mutex);
    Tracked* slot = nullptr;
    for (Tracked& t : g_tracked) {
        if (t.warp == warp) slot = &t;
    }
    if (!slot) {
        for (Tracked& t : g_tracked) {
            if (!t.warp) slot = &t;
        }
        if (!slot) slot = &g_tracked[0];
        const uint64_t at = GetTickCount64();
        *slot = Tracked{warp, at, at, StateName(was)};
    }
    const uint64_t at = GetTickCount64();
    if (at - slot->stateAt >= kStateTimeMs && slot->states.size() < 1400) {
        char took[32];
        std::snprintf(took, sizeof(took), " %.2f s", (at - slot->stateAt) / 1000.0);
        slot->states += took;
    }
    slot->stateAt = at;
    if (slot->states.size() < 1400) slot->states += std::string(" > ") + StateName(state);
    if (state == kStateDone) {
        if (Budget()) {
            Log("title scene: warp %s to \"%s\", flags 0x%X: %s in %.1f s; %s", RvaText(warp).c_str(),
                Text(Read<uintptr_t>(warp + kWarpWorld)).c_str(),
                Read<uint32_t>(warp + kWarpFlags), slot->states.c_str(),
                (GetTickCount64() - slot->since) / 1000.0, Facts().c_str());
        }
        *slot = Tracked{};
    }
}

// --- The lobby report (read only; docs/INGAME-LOBBY.md) ----------------------------------------

int Global32(LobbyId id, bool byte) {
    if (!g_lobby[id].ok(kLobbyPieces[id])) return -1;
    const uintptr_t at = Base() + g_lobby[id].data;
    if (byte) {
        uint8_t v = 0;
        return Copy(at, &v, sizeof(v)) ? v : -1;
    }
    int32_t v = 0;
    return Copy(at, &v, sizeof(v)) ? v : -1;
}

LobbyReading ReadLobby(uint64_t now, uint64_t worldAt, uint64_t* lastPoses) {
    LobbyReading r;
    r.sinceWorldS = (now - worldAt) / 1000.0;
    const uintptr_t game = g_game.load(std::memory_order_relaxed);
    if (game) {
        r.world = Text(Read<uintptr_t>(game + kGameWorldName));
        r.title = Read<uint64_t>(game + kGameWorldHash) == kTitleWorldHash;
    }
    r.islandAsTitle = g_islandIsTitle.load(std::memory_order_relaxed);

    camera::Snapshot snap{};
    if (camera::GetSnapshot(&snap) && snap.valid) {
        r.camOk = true;
        std::memcpy(r.camPos, snap.position, sizeof(r.camPos));
        std::memcpy(r.camFwd, snap.forward, sizeof(r.camFwd));
        r.camAgeMs = now >= snap.tickMs ? now - snap.tickMs : 0;
    }
    const uint64_t poses = camera::MainPoses();
    if (*lastPoses != ~0ull) r.poses = static_cast<long long>(poses - *lastPoses);
    *lastPoses = poses;

    if (g_lobby[kLobbyHero].ok(kLobbyPieces[kLobbyHero])) {
        uintptr_t jin = 0;
        r.jinRead = Copy(Base() + g_lobby[kLobbyHero].data, &jin, sizeof(jin));
        r.jin = r.jinRead && jin >= 0x10000 ? jin : 0;
        float at[3] = {};
        if (r.jin && Copy(r.jin + kHeroPos, at, sizeof(at)) && std::isfinite(at[0]) &&
            std::isfinite(at[1]) && std::isfinite(at[2])) {
            r.jinPosOk = true;
            std::memcpy(r.jinPos, at, sizeof(at));
        }
    }
    r.bank = Global32(kLobbyBank, true);
    r.session = Global32(kLobbySession, false);
    r.gate = Global32(kLobbyGate, false);
    return r;
}

DWORD WINAPI LobbyWorker(void*) {
    uint64_t seenWorld = 0, lastAt = 0, lastPoses = ~0ull;
    int lines = 0, total = 0;
    for (;;) {
        Sleep(250);
        const uint64_t worldAt = g_worldAt.load(std::memory_order_relaxed);
        if (worldAt != seenWorld) {
            seenWorld = worldAt;
            lastAt = 0;
            lines = 0;
        }
        const uint64_t now = GetTickCount64();
        if (!LobbyDue(now, worldAt, lastAt, lines, total)) {
            if (total >= kLobbyLineBudget) return 0;
            continue;
        }
        lastAt = now;
        ++lines;
        ++total;
        Log("%s", LobbyLine(ReadLobby(now, worldAt, &lastPoses)).c_str());
    }
}

std::string ReadFile(const std::wstring& path, bool* there) {
    switches::Stream file(path);
    *there = static_cast<bool>(file);
    return *there ? std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>())
                  : std::string();
}

}  // namespace

void Start(const std::wstring& dir, bool safeMode) {
    bool there = false;
    const std::string text = ReadFile(dir + L"title_scene.txt", &there);
    int bad = 0;
    Settings s = Parse(text, &bad);
    if (!there) {
        Log("title scene: off (no title_scene.txt): the title is ghost_title");
        return;
    }
    if (safeMode && s.mode != Mode::Off) {
        Log("title scene: off (safe mode; %s asked for)", ModeName(s.mode));
        return;
    }
    if (s.mode == Mode::Off) {
        Log("title scene: off (title_scene.txt, %d lines not understood)", bad);
        return;
    }

    // The checks. probe needs the three hooks' code; legends and mission also the adder,
    // Legends' own use of it and the two literals.
    const bool warp = Same(kRequestWarpAt, kRequestWarpCode, sizeof(kRequestWarpCode));
    const bool call = Same(kTitleCallFrom, kTitleCallCode, sizeof(kTitleCallCode));
    const bool hash = Same(kSetHashFrom, kSetHashCode, sizeof(kSetHashCode));
    const bool state = Same(kSetStateAt, kSetStateCode, sizeof(kSetStateCode));
    const uintptr_t game = GameObject();
    bool adder = true, legends = true, literals = true;
    if (ChangesScene(s.mode)) {
        adder = Same(kAddPathAt, kAddPathCode, sizeof(kAddPathCode));
        for (const Piece& p : kLegendsPieces) legends = legends && Same(p.at, p.code, p.n);
        literals = Same(kTitleLiteral, kTitleLiteralCode, sizeof(kTitleLiteralCode)) &&
                   Same(kIslandLiteral, kIslandLiteralCode, sizeof(kIslandLiteralCode));
    }
    const bool checked = warp && call && hash && state && game && adder && legends && literals;
    const char* const notAsked = "not needed by probe";
    Log("title scene: the game's code (%s): RequestWarp +0x%X %s, WarpForTitleWorld's call "
        "+0x%X..+0x%X %s, the world hash's store +0x%X %s, the warp's state setter +0x%X %s, the "
        "game object (+0x%X's lea) %s, the mission path adder +0x%X %s, Legends' menu warp "
        "+0x864B30 %s, the world literals +0x%X / +0x%X %s",
        ModeName(s.mode), static_cast<unsigned>(kRequestWarpAt), warp ? "found" : "NOT found",
        static_cast<unsigned>(kTitleCallFrom), static_cast<unsigned>(kTitleCallReturn),
        call ? "found" : "NOT found", static_cast<unsigned>(kSetHashAt), hash ? "found" : "NOT found",
        static_cast<unsigned>(kSetStateAt), state ? "found" : "NOT found",
        static_cast<unsigned>(kGameLeaAt), game ? "found" : "NOT found",
        static_cast<unsigned>(kAddPathAt),
        !ChangesScene(s.mode) ? notAsked : (adder ? "found" : "NOT found"),
        !ChangesScene(s.mode) ? notAsked : (legends ? "found" : "NOT found"),
        static_cast<unsigned>(kTitleLiteral), static_cast<unsigned>(kIslandLiteral),
        !ChangesScene(s.mode) ? notAsked : (literals ? "found" : "NOT found"));
    // The research's facts the probe logs beside each warp (optional: "?" when not found).
    pieces::FindAll("title scene", kFacts, kFactCount, g_facts);
    if (!checked) {
        Log("title scene: NOT available (%s asked for): a piece above is NOT found (another game "
            "build?); the title is ghost_title",
            ModeName(s.mode));
        return;
    }
    g_game.store(game, std::memory_order_relaxed);
    g_settings = s;
    g_logAll.store(true, std::memory_order_relaxed);

    g_warpHook = safetyhook::create_mid(reinterpret_cast<void*>(Base() + kRequestWarpAt), TSV_PERF_MID(OnRequestWarp, "TitleSceneGame: OnRequestWarp"));
    g_hashHook = safetyhook::create_mid(reinterpret_cast<void*>(Base() + kSetHashAt), TSV_PERF_MID(OnWorldHash, "TitleSceneGame: OnWorldHash"));
    g_stateHook = safetyhook::create_mid(reinterpret_cast<void*>(Base() + kSetStateAt), TSV_PERF_MID(OnSetState, "TitleSceneGame: OnSetState"));
    const bool warpOk = static_cast<bool>(g_warpHook);
    const bool hashOk = static_cast<bool>(g_hashHook);
    const bool stateOk = static_cast<bool>(g_stateHook);
    if (!warpOk || !hashOk || !stateOk) {
        // All or nothing: a swap without the hash store would leave the game out of its title.
        g_warpHook = {};
        g_hashHook = {};
        g_stateHook = {};
        Log("title scene: NOT available: a hook failed (RequestWarp %s, the hash store %s, the "
            "state setter %s); the title is ghost_title",
            warpOk ? "ok" : "failed", hashOk ? "ok" : "failed", stateOk ? "ok" : "failed");
        return;
    }
    g_checked.store(true, std::memory_order_relaxed);
    // The lobby report: read only, whatever the mode (docs/INGAME-LOBBY.md).
    if (pieces::FindAll("title scene lobby", kLobbyPieces, kLobbyCount, g_lobby)) {
        Log("title scene: lobby report on: after each world loads, a line every %llu s for %llu s "
            "(the camera, the main view's poses, Jin, the bank, session and Legends gate states)",
            static_cast<unsigned long long>(kLobbyEveryMs / 1000),
            static_cast<unsigned long long>(kLobbyWindowMs / 1000));
    } else {
        Log("title scene: lobby report on, with \"?\" for what was NOT found above");
    }
    if (HANDLE worker = CreateThread(nullptr, 0, LobbyWorker, nullptr, 0, nullptr)) CloseHandle(worker);
    if (s.mode == Mode::Probe) {
        Log("title scene: PROBE (title_scene.txt, %d lines not understood): every warp request, "
            "every world loaded and every warp's states are logged; nothing is changed (game "
            "object %s)", bad, RvaText(game).c_str());
    } else if (s.mode == Mode::Legends) {
        Log("title scene: LEGENDS (title_scene.txt, %d lines not understood): the title's warp "
            "goes to the island \"tsu\" with Legends' menu mission (m_lm_menu > t_menu), flags "
            "%s (0x%X), up to %d times a launch, bounce %d s; the island is stored as the title "
            "while it is up; also logs every warp (game object %s)",
            bad, FlagsName(s.flags), SwapFlags(s), s.tries, s.bounceS, RvaText(game).c_str());
    } else {
        Log("title scene: MISSION (title_scene.txt, %d lines not understood): the title's warp "
            "keeps ghost_title and gets Legends' menu mission (m_lm_menu > t_menu), up to %d "
            "times a launch; also logs every warp (game object %s)",
            bad, s.tries, RvaText(game).c_str());
    }
}

bool ShowsScene() {
    return g_checked.load(std::memory_order_relaxed) && ChangesScene(g_settings.mode);
}

}  // namespace tsv::titlescene
