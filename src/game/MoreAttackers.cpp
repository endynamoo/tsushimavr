#include "game/MoreAttackers.h"

#include <windows.h>
#include <intrin.h>

#include <atomic>
#include <cstring>
#include <mutex>

#include <safetyhook.hpp>

#include "common/Log.h"

namespace tsv::attackers {
namespace {

// The game's code that the changes rely on, byte for byte (build v1053.9.0623.1807).
struct Code {
    uintptr_t offset;
    const uint8_t* bytes;
    size_t size;
};
template <size_t N>
constexpr Code Bytes(uintptr_t offset, const uint8_t (&bytes)[N]) {
    return {offset, bytes, N};
}

// lea rdx,[kMeleeBudget] in the melee chooser (+0xAE8AC0), and lea rcx,[kMeleeBudget] in
// the cost of a group (+0xAEB890).
constexpr uint8_t kBudgetUse[] = {0x48, 0x8D, 0x15, 0x37, 0x9A, 0x73, 0x00};
constexpr uint8_t kCostUse[] = {0x48, 0x8D, 0x0D, 0xDF, 0x6B, 0x73, 0x00};
// lea rax,[image]; movss xmm6,[rax+rcx*4+kArchers(+0x10)] in the archer chooser.
constexpr uint8_t kArcherUse[] = {0x48, 0x8D, 0x05, 0xCE, 0x66, 0x51, 0xFF, 0xF3,
                                  0x0F, 0x10, 0xB4, 0x88, 0xD0, 0x28, 0x22, 0x01};
constexpr uint8_t kArcherUse2[] = {0x48, 0x8D, 0x05, 0xB4, 0x66, 0x51, 0xFF, 0xF3,
                                   0x0F, 0x10, 0xB4, 0x88, 0xC0, 0x28, 0x22, 0x01};
// test al,al; je; mov rax,[rbp-0x48]; cmp rax,[local hero]; mov eax,1; cmove ebx,eax
constexpr uint8_t kOneArcherCode[] = {0x84, 0xC0, 0x74, 0x13, 0x48, 0x8B, 0x45, 0xB8,
                                      0x48, 0x3B, 0x05, 0x4B, 0xD5, 0x9D, 0x02, 0xB8,
                                      0x01, 0x00, 0x00, 0x00, 0x0F, 0x44, 0xD8};
constexpr uintptr_t kOneArcherCodeAt = 0xAE99C6;

// SetMeleeWave(director, list), the native side of the script's SET_MELEE_ATTACK_WAVE.
constexpr uintptr_t kSetMeleeWave = 0xAF2B00;
constexpr uint8_t kSetMeleeWaveCode[] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74,
                                         0x24, 0x18, 0x57, 0x41, 0x56, 0x41, 0x57, 0x48,
                                         0x83, 0xEC, 0x20, 0x4C, 0x8B, 0xFA, 0x48, 0x8B,
                                         0xF1, 0x8B, 0x91, 0x08, 0x0D, 0x00, 0x00};
// SetArrowWave(director, archers, melee): SET_ARROW_ATTACK_WAVE. Archers shoot (role 3)
// and the melee list attacks (role 0) in the same wave.
constexpr uintptr_t kSetArrowWave = 0xAF1AD0;
constexpr uint8_t kSetArrowWaveCode[] = {0x48, 0x89, 0x6C, 0x24, 0x18, 0x48, 0x89, 0x7C, 0x24,
                                         0x20, 0x41, 0x56, 0x48, 0x83, 0xEC, 0x30, 0x49, 0x8B,
                                         0xE8, 0x4C, 0x8B, 0xF2, 0x48, 0x8B, 0xF9};
// ChooseArchers(director, out): CHOOSE_RANGED_ATTACKERS, with the counts above.
constexpr uintptr_t kChooseArchers = 0xAE92E0;
constexpr uint8_t kChooseArchersCode[] = {0x4C, 0x8B, 0xDC, 0x55, 0x57, 0x41, 0x57,
                                          0x49, 0x8D, 0xAB, 0x38, 0xFF, 0xFF, 0xFF,
                                          0x48, 0x81, 0xEC, 0xB0, 0x01, 0x00, 0x00};
// The only places that could make the out list bigger, which the mod's own list must never
// need: they grow it only past its capacity (+0x14).
constexpr uint8_t kGrowForMembers[] = {0x8B, 0x91, 0x38, 0x04, 0x00, 0x00};  // +0xAE9326
constexpr uint8_t kGrowCheck[] = {0x3B, 0x50, 0x14, 0x7E, 0x08};             // +0xAE9336
constexpr uint8_t kPickGrow[] = {0x45, 0x3B, 0x68, 0x14, 0x7E, 0x0B};        // +0xAE78E8
constexpr uint8_t kPickPush[] = {0x41, 0x3B, 0x4C, 0x24, 0x14, 0x7E, 0x64};  // +0xAE7C34
// The script's SET_MELEE_ATTACK_WAVE calls SetMeleeWave from here (two calls). Only those
// waves are changed: the game's own melee waves (attack requests) are left alone.
constexpr uint8_t kScriptCall1[] = {0xE8, 0xEA, 0xD3, 0xDF, 0xFF, 0x48, 0x83, 0xC4, 0x48, 0xC3};
constexpr uint8_t kScriptCall2[] = {0xE8, 0xD2, 0xD3, 0xDF, 0xFF, 0x48, 0x83, 0xC4, 0x48, 0xC3};
constexpr uintptr_t kScriptReturn1 = 0xCF5716, kScriptReturn2 = 0xCF572E;

// Archers not counted. The melee chooser reads the current wave's kind and jumps by the
// byte table (+0xAE8B20..+0xAE8B7F); the three targets set the rule (1, 0, -1) in r12d.
constexpr uint8_t kRuleCode[] = {
    0x45, 0x39, 0xB7, 0x54, 0x04, 0x00, 0x00, 0x74, 0x51, 0x41, 0x8B, 0x87, 0x50, 0x04, 0x00,
    0x00, 0x25, 0x0F, 0x00, 0x00, 0x80, 0x7D, 0x07, 0xFF, 0xC8, 0x83, 0xC8, 0xF0, 0xFF, 0xC0,
    0x48, 0x98, 0x49, 0x8B, 0x8C, 0xC7, 0x58, 0x04, 0x00, 0x00, 0x48, 0x8B, 0x01, 0xFF, 0x50,
    0x30, 0x83, 0xF8, 0x11, 0x77, 0x27, 0x48, 0x8D, 0x15, 0xA6, 0x74, 0x51, 0xFF, 0x48, 0x98,
    0x0F, 0xB6, 0x84, 0x02, 0x78, 0x90, 0xAE, 0x00, 0x8B, 0x8C, 0x82, 0x6C, 0x90, 0xAE, 0x00,
    0x48, 0x03, 0xCA, 0xFF, 0xE1, 0x44, 0x8B, 0xE3, 0xEB, 0x0B, 0x45, 0x8B, 0xE6, 0xEB, 0x06,
    0x41, 0xBC, 0xFF, 0xFF, 0xFF, 0xFF};
constexpr uintptr_t kRuleCodeAt = 0xAE8B20;
// The three jump targets (+0xAE8B70 r12d = 1, +0xAE8B75 0, +0xAE8B7A -1).
constexpr uint8_t kRuleTargets[] = {0x70, 0x8B, 0xAE, 0x00, 0x75, 0x8B, 0xAE, 0x00,
                                    0x7A, 0x8B, 0xAE, 0x00};
constexpr uintptr_t kRuleTargetsAt = 0xAE906C;
// The rule only changes how groups are scored (+0xAEB7C7) and whether the last attackers
// are kept (+0xAE8EA6).
constexpr uint8_t kRuleScore[] = {0x45, 0x85, 0xE4, 0x74, 0x42, 0x41, 0x83, 0xFC, 0x01, 0x75, 0x67};
constexpr uint8_t kRuleKeep[] = {0x45, 0x85, 0xE4, 0x0F, 0x85, 0xED, 0x00, 0x00, 0x00};

// ChooseMelee(director, withOthers, trainer, rule, out): CHOOSE_MELEE_ATTACKERS, as the
// game's CHOOSE_ATTACKERS_FROM_WAVEK calls it for a melee wave (1, -1, -1). It makes the
// out list at least 4 long (+0xAE8AFF) and adds to it only past its capacity (+0xA3FADF).
constexpr uintptr_t kChooseMelee = 0xAE8AC0;
constexpr uint8_t kChooseMeleeCode[] = {
    0x48, 0x8B, 0xC4, 0x88, 0x50, 0x10, 0x55, 0x57, 0x41, 0x55, 0x48, 0x8D, 0x6C, 0x24, 0x80,
    0x48, 0x81, 0xEC, 0x80, 0x01, 0x00, 0x00, 0x48, 0x89, 0x58, 0x08, 0x41, 0x8B, 0xF8, 0x48,
    0x89, 0x70, 0xE0, 0xBE, 0x04, 0x00, 0x00, 0x00, 0x4C, 0x89, 0x60, 0xD8, 0x45, 0x8B, 0xE1,
    0x4C, 0x89, 0x70, 0xD0, 0x4C, 0x89, 0x78, 0xC8, 0x4C, 0x8B, 0xF9, 0x48, 0x8B, 0x85, 0xC0,
    0x00, 0x00, 0x00, 0x39, 0x70, 0x14, 0x7D, 0x0A};
constexpr uint8_t kMeleeAppend[] = {0xE8, 0xFD, 0x6A, 0xF5, 0xFF};  // +0xAE8FBE
constexpr uint8_t kAppendGrow[] = {0x3B, 0x4B, 0x14, 0x7E, 0x69};   // +0xA3FADF
// The script's SET_ARROW_ATTACK_WAVE calls SetArrowWave from here (two calls).
constexpr uint8_t kArrowCall1[] = {0xE8, 0x22, 0x9F, 0xE0, 0xFF, 0x48, 0x83, 0xC4, 0x68, 0xC3};
constexpr uint8_t kArrowCall2[] = {0xE8, 0x07, 0x9F, 0xE0, 0xFF, 0x48, 0x83, 0xC4, 0x68, 0xC3};
constexpr uintptr_t kArrowReturn1 = 0xCE7BAE, kArrowReturn2 = 0xCE7BC9;

// The local hero (Jin), as +0xAE99CE compares it.
constexpr uintptr_t kLocalHero = 0x34C6F20;
// In the director: the one it fights, its members (stride 0x90) and how many, a pending
// request's kind (-1 for none) and a trainer's (-1 for none).
constexpr uintptr_t kTarget = 0x38, kMemberCount = 0x438, kRequest = 0xAB0, kTrainer = 0xD08;
constexpr int kMostMembers = 64;  // the mod's list holds this many
constexpr int kMostMelee = 4;     // the game's groups hold 4

// What the script passes: the actors and how many.
struct ListView {
    const uintptr_t* data;
    int32_t count;
    int32_t unused;
};
// The game's growable list, as +0xAF5B5A builds one. Its capacity is never passed, so it
// never grows, and its allocator is never used.
struct GameList {
    uintptr_t* data;
    int32_t count;
    int32_t unused;
    int32_t kind;      // 5, as the game's
    int32_t capacity;
    int32_t most;      // 0x7FFFFFFF, as the game's
    int32_t unused2;
    uint8_t allocator[16];
};
static_assert(sizeof(GameList) == 0x30);

using ChooseArchersFn = void (*)(uintptr_t director, GameList* out);
using SetArrowWaveFn = void (*)(uintptr_t director, const ListView* archers,
                                const ListView* melee);
using ChooseMeleeFn = void (*)(uintptr_t director, bool withOthers, int32_t trainer,
                               int32_t rule, GameList* out);

uintptr_t g_base = 0;
bool g_tablesReady = false;  // the tables and their users are as expected
bool g_jumpReady = false;
bool g_ruleReady = false;    // the wave rule table and its users are as expected
SafetyHookInline g_hook;
SafetyHookInline g_arrowHook;  // the script's arrow waves get melee attackers too
std::atomic<bool> g_together{false};
std::atomic<bool> g_free{false};
std::atomic<bool> g_failed{false};  // the game grew the mod's list: never again

std::mutex g_lock;  // the tables, and what is written
bool g_written = false;
Settings g_now;

std::mutex g_gateLock;
Gate g_gate;
std::atomic<uint64_t> g_scriptWaves{0};  // melee waves the script asked for
std::atomic<uint64_t> g_otherWaves{0};   // and the game's own
std::atomic<uint64_t> g_mixed{0};        // made into arrow waves with melee attackers
std::atomic<uint64_t> g_arrowWaves{0};   // arrow waves the script asked for
std::atomic<uint64_t> g_filled{0};       // and given melee attackers

bool Matches(const Code& code) {
    return std::memcmp(reinterpret_cast<const void*>(g_base + code.offset), code.bytes,
                       code.size) == 0;
}

// No C++ objects in the functions with __try: they must not need unwinding.
bool Read(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000) {
        return false;
    }
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template <typename T>
bool ReadValue(uintptr_t address, T* out) {
    return Read(address, out, sizeof(T));
}

// The game's image is read-only there: open it, write, and close it again.
bool Write(uintptr_t address, const void* bytes, size_t size, bool code) {
    DWORD old = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(address), size,
                        code ? PAGE_EXECUTE_READWRITE : PAGE_READWRITE, &old)) {
        return false;
    }
    std::memcpy(reinterpret_cast<void*>(address), bytes, size);
    DWORD ignored = 0;
    VirtualProtect(reinterpret_cast<void*>(address), size, old, &ignored);
    if (code) {
        FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(address), size);
    }
    return true;
}

// The game's or the raised tables, and the one-archer rule. Under g_lock.
bool WriteTables(bool on, const Settings& s) {
    float budget[kBudgets];
    float archers[kArcherCounts];
    if (on) {
        Budgets(kGameBudget, s.melee, budget);
        ArcherCounts(kGameArchers, s.archers, archers);
    } else {
        std::memcpy(budget, kGameBudget, sizeof(budget));
        std::memcpy(archers, kGameArchers, sizeof(archers));
    }
    bool ok = Write(g_base + kMeleeBudget, budget, sizeof(budget), false) &&
              Write(g_base + kArchers, archers, sizeof(archers), false);
    if (g_jumpReady) {
        const uint8_t jump = on ? kJmp : kJe;
        ok = Write(g_base + kOneArcher, &jump, 1, true) && ok;
    }
    return ok;
}

// The arrow wave's rule for the melee chooser: the melee wave's when archers are not
// counted. Under g_lock.
bool WriteRule(bool free) {
    if (!g_ruleReady) {
        return false;
    }
    const uint8_t rule = free ? kMeleeRule : kGameWaveRules[kArrowWave];
    return Write(g_base + kArrowRule, &rule, 1, true);
}

// The director fights Jin with no request of its own and no trainer.
bool Ordinary(uintptr_t director, int32_t* members) {
    uintptr_t target = 0, hero = 0;
    int32_t request = 0, trainer = 0;
    return ReadValue(director + kTarget, &target) && ReadValue(g_base + kLocalHero, &hero) &&
           hero && target == hero && ReadValue(director + kRequest, &request) &&
           request == -1 && ReadValue(director + kTrainer, &trainer) && trainer == -1 &&
           ReadValue(director + kMemberCount, members) && *members >= 1 &&
           *members <= kMostMembers;
}

void CallSetArrowWave(uintptr_t director, const ListView* archers, const ListView* melee) {
    if (g_arrowHook) {
        g_arrowHook.call<void>(director, archers, melee);
    } else {
        reinterpret_cast<SetArrowWaveFn>(g_base + kSetArrowWave)(director, archers, melee);
    }
}

// The director's state that allows a mixed wave: it fights Jin, the script's ordinary
// melee wave (no pending request of its own, no trainer), and not too many members.
bool Allowed(uintptr_t director, const ListView* melee, uintptr_t* meleeActors,
             int32_t* meleeCount, int32_t* members) {
    uintptr_t data = 0;
    int32_t count = 0;
    if (!ReadValue(reinterpret_cast<uintptr_t>(melee), &data) ||
        !ReadValue(reinterpret_cast<uintptr_t>(melee) + 8, &count) || count < 1 ||
        count > kMostMelee || !Read(data, meleeActors, count * sizeof(uintptr_t)) ||
        !Ordinary(director, members)) {
        return false;
    }
    *meleeCount = count;
    return true;
}

// Makes the script's melee wave the game's own arrow wave with the same melee attackers,
// and the archers that the game chooses. False to leave it a melee wave.
bool Together(uintptr_t director, const ListView* melee, uintptr_t from) {
    const bool script = from == kScriptReturn1 || from == kScriptReturn2;
    (script ? g_scriptWaves : g_otherWaves).fetch_add(1, std::memory_order_relaxed);
    if (!script || !g_together.load(std::memory_order_relaxed) ||
        g_failed.load(std::memory_order_relaxed)) {
        return false;
    }
    uintptr_t meleeActors[kMostMelee] = {};
    int32_t meleeCount = 0, members = 0;
    if (!Allowed(director, melee, meleeActors, &meleeCount, &members)) {
        return false;
    }
    const uint64_t now = GetTickCount64();
    {
        std::lock_guard guard(g_gateLock);
        if (!g_gate.May(director, now)) {
            return false;
        }
    }
    uintptr_t archers[kMostMembers] = {};
    GameList out{archers, 0, 0, 5, kMostMembers, 0x7FFFFFFF, 0, {}};
    reinterpret_cast<ChooseArchersFn>(g_base + kChooseArchers)(director, &out);
    if (out.data != archers || out.count < 0 || out.count > kMostMembers) {
        // Not expected (members <= capacity). The game's buffer is left to it: a small leak.
        g_failed.store(true);
        Log("attackers: the archer list grew (%d); archers with melee OFF until a restart",
            out.count);
        return false;
    }
    const int chosen = out.count;
    const int n = RemoveShared(archers, chosen, meleeActors, meleeCount);
    if (n == 0) {
        return false;
    }
    const ListView view{archers, n, 0};
    CallSetArrowWave(director, &view, melee);
    {
        std::lock_guard guard(g_gateLock);
        g_gate.Mixed(director, now);
    }
    const uint64_t mixed = g_mixed.fetch_add(1, std::memory_order_relaxed) + 1;
    Log("attackers: wave %llu: %d archer(s) shoot while %d attack (of %d; %d chosen; "
        "script melee waves %llu, the game's own %llu)",
        static_cast<unsigned long long>(mixed), n, meleeCount, members, chosen,
        static_cast<unsigned long long>(g_scriptWaves.load(std::memory_order_relaxed)),
        static_cast<unsigned long long>(g_otherWaves.load(std::memory_order_relaxed)));
    return true;
}

void OnSetMeleeWave(uintptr_t director, const ListView* melee) {
    const uintptr_t from = reinterpret_cast<uintptr_t>(_ReturnAddress()) - g_base;
    if (!Together(director, melee, from)) {
        g_hook.call<void>(director, melee);
    }
}

// The script's arrow wave without melee attackers holds every melee enemy back (role 2,
// wait) while the archers shoot. Archers not counted: the game's melee chooser picks the
// melee attackers too, as for a melee wave, and they attack while the archers shoot.
// False to leave the wave as the script asked.
bool Fill(uintptr_t director, const ListView* archers, const ListView* melee, uintptr_t from) {
    if (from != kArrowReturn1 && from != kArrowReturn2) {
        return false;  // the game's own arrow waves, and the mod's
    }
    g_arrowWaves.fetch_add(1, std::memory_order_relaxed);
    if (!g_free.load(std::memory_order_relaxed) || g_failed.load(std::memory_order_relaxed)) {
        return false;
    }
    uintptr_t archerData = 0;
    int32_t meleeCount = -1, archerCount = -1, members = 0;
    if (!ReadValue(reinterpret_cast<uintptr_t>(melee) + 8, &meleeCount) || meleeCount != 0 ||
        !ReadValue(reinterpret_cast<uintptr_t>(archers), &archerData) ||
        !ReadValue(reinterpret_cast<uintptr_t>(archers) + 8, &archerCount) ||
        archerCount < 1 || archerCount > kMostMembers || !Ordinary(director, &members)) {
        return false;
    }
    uintptr_t shooting[kMostMembers] = {};
    if (!Read(archerData, shooting, archerCount * sizeof(uintptr_t))) {
        return false;
    }
    uintptr_t chosen[kMostMembers] = {};
    GameList out{chosen, 0, 0, 5, kMostMembers, 0x7FFFFFFF, 0, {}};
    reinterpret_cast<ChooseMeleeFn>(g_base + kChooseMelee)(director, true, -1, -1, &out);
    if (out.data != chosen || out.count < 0 || out.count > kMostMembers) {
        g_failed.store(true);
        Log("attackers: the melee list grew (%d); archers not counted OFF until a restart",
            out.count);
        return false;
    }
    const int picked = out.count;
    const int n = RemoveShared(chosen, picked, shooting, archerCount);
    if (n == 0) {
        return false;
    }
    const ListView view{chosen, n, 0};
    g_arrowHook.call<void>(director, archers, &view);
    const uint64_t filled = g_filled.fetch_add(1, std::memory_order_relaxed) + 1;
    Log("attackers: archer wave %llu: %d archer(s) shoot and %d melee attack too, archers "
        "not counted (of %d; script arrow waves %llu)",
        static_cast<unsigned long long>(filled), archerCount, n, members,
        static_cast<unsigned long long>(g_arrowWaves.load(std::memory_order_relaxed)));
    return true;
}

void OnSetArrowWave(uintptr_t director, const ListView* archers, const ListView* melee) {
    const uintptr_t from = reinterpret_cast<uintptr_t>(_ReturnAddress()) - g_base;
    if (!Fill(director, archers, melee, from)) {
        g_arrowHook.call<void>(director, archers, melee);
    }
}

}  // namespace

void Install(uintptr_t base) {
    g_base = base;
    // The tables are only written if they and every place that reads them are as expected.
    const bool tables =
        Matches(Bytes(0xAE8D22, kBudgetUse)) && Matches(Bytes(0xAEBB7A, kCostUse)) &&
        Matches(Bytes(0xAE992B, kArcherUse)) && Matches(Bytes(0xAE9945, kArcherUse2)) &&
        std::memcmp(reinterpret_cast<const void*>(base + kMeleeBudget), kGameBudget,
                    sizeof(kGameBudget)) == 0 &&
        std::memcmp(reinterpret_cast<const void*>(base + kArchers), kGameArchers,
                    sizeof(kGameArchers)) == 0;
    g_tablesReady = tables;
    g_jumpReady = tables && Matches(Bytes(kOneArcherCodeAt, kOneArcherCode));
    const bool hook = Matches(Bytes(kSetMeleeWave, kSetMeleeWaveCode)) &&
                      Matches(Bytes(kSetArrowWave, kSetArrowWaveCode)) &&
                      Matches(Bytes(kChooseArchers, kChooseArchersCode)) &&
                      Matches(Bytes(0xAE9326, kGrowForMembers)) &&
                      Matches(Bytes(0xAE9336, kGrowCheck)) &&
                      Matches(Bytes(0xAE78E8, kPickGrow)) &&
                      Matches(Bytes(0xAE7C34, kPickPush)) &&
                      Matches(Bytes(0xCF5711, kScriptCall1)) &&
                      Matches(Bytes(0xCF5729, kScriptCall2)) && g_jumpReady;
    // Archers not counted: the rule table, the code that reads it and what the rule changes.
    g_ruleReady = Matches(Bytes(kRuleCodeAt, kRuleCode)) &&
                  Matches(Bytes(kRuleTargetsAt, kRuleTargets)) &&
                  std::memcmp(reinterpret_cast<const void*>(base + kWaveRules), kGameWaveRules,
                              sizeof(kGameWaveRules)) == 0 &&
                  Matches(Bytes(0xAEB7C7, kRuleScore)) && Matches(Bytes(0xAE8EA6, kRuleKeep));
    // The script's arrow waves: the melee chooser and the places that could grow its list.
    const bool arrows = Matches(Bytes(kSetArrowWave, kSetArrowWaveCode)) &&
                        Matches(Bytes(kChooseMelee, kChooseMeleeCode)) &&
                        Matches(Bytes(0xAE8FBE, kMeleeAppend)) &&
                        Matches(Bytes(0xA3FADF, kAppendGrow)) &&
                        Matches(Bytes(0xCE7BA9, kArrowCall1)) &&
                        Matches(Bytes(0xCE7BC4, kArrowCall2));
    if (arrows) {
        g_arrowHook = safetyhook::create_inline(reinterpret_cast<void*>(base + kSetArrowWave),
                                                reinterpret_cast<void*>(&OnSetArrowWave));
    }
    if (hook) {
        g_hook = safetyhook::create_inline(reinterpret_cast<void*>(base + kSetMeleeWave),
                                           reinterpret_cast<void*>(&OnSetMeleeWave));
    }
    Log("attackers: tables %s, one-archer rule %s, archers with melee %s, archers not "
        "counted: wave rule %s, arrow waves %s (more_attackers.txt turns them on)",
        tables ? "ready" : "NOT ready (not as expected)", g_jumpReady ? "ready" : "NOT ready",
        g_hook ? "ready" : "NOT ready", g_ruleReady ? "ready" : "NOT ready",
        g_arrowHook ? "ready" : "NOT ready");
}

void Remove() {
    g_together.store(false);
    g_free.store(false);
    g_hook = {};
    g_arrowHook = {};
    std::lock_guard guard(g_lock);
    if (g_written && g_tablesReady && WriteTables(false, {})) {
        g_written = false;
    }
    if (g_ruleReady) {
        WriteRule(false);
    }
}

void Set(bool on, const Settings& settings) {
    std::lock_guard guard(g_lock);
    const bool together = on && settings.together && static_cast<bool>(g_hook);
    const bool free = on && settings.free;
    const bool changed = on != g_written ||
                         (on && (settings.melee != g_now.melee ||
                                 settings.archers != g_now.archers ||
                                 settings.together != g_now.together ||
                                 settings.free != g_now.free));
    if (!changed) {
        return;
    }
    if (g_tablesReady) {
        if (!WriteTables(on, settings)) {
            Log("attackers: writing the tables FAILED");
        }
    }
    const bool ruleWritten = WriteRule(free);
    if (g_ruleReady && !ruleWritten) {
        Log("attackers: writing the wave rule FAILED");
    }
    g_together.store(together);
    g_free.store(free && static_cast<bool>(g_arrowHook));
    g_written = on;
    g_now = settings;
    if (!on) {
        Log("attackers: off, the game's own tables are back (%llu mixed waves, %llu archer "
            "waves with melee)",
            static_cast<unsigned long long>(g_mixed.load()),
            static_cast<unsigned long long>(g_filled.load()));
        return;
    }
    float budget[kBudgets];
    float archers[kArcherCounts];
    Budgets(kGameBudget, settings.melee, budget);
    ArcherCounts(kGameArchers, settings.archers, archers);
    Log("attackers: ON: melee budget +%.1f (%.1f..%.1f)%s, archers +%.1f (%.2f..%.2f, "
        "%.2f..%.2f)%s, one-archer rule %s, archers with melee %s",
        settings.melee, budget[0], budget[kBudgets - 1], g_tablesReady ? "" : " NOT written",
        settings.archers, archers[0], archers[3], archers[4], archers[7],
        g_tablesReady ? "" : " NOT written", g_jumpReady ? "off" : "kept",
        together ? "ON" : (settings.together ? "NOT ready" : "off"));
    const char* rule = !free ? "keeps the game's rule"
                       : ruleWritten ? "lets melee groups form as a melee wave does"
                                     : "NOT changed (not ready)";
    const char* waves = !free ? "as the game's"
                        : g_arrowHook ? "get melee attackers"
                                      : "NOT changed (not ready)";
    Log("attackers: archers not counted %s: an arrow wave %s, the script's arrow waves %s",
        free ? "ON" : "off", rule, waves);
}

}  // namespace tsv::attackers
