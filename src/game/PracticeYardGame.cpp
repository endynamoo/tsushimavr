#include "game/PracticeYardGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "game/AnimalKind.h"
#include "game/IntroHorde.h"
#include "game/MoreEnemies.h"
#include "game/PracticeYard.h"
#include "game/RoomMove.h"
#include "game/SpawnSystem.h"
#include "game/VrMainMenuGame.h"

// The practice yard (PracticeYard.h): the dummies made, led to their posts and held passive.
namespace tsv::practiceyard {
namespace {

// SetInstruction (+0xA84280, build v1053.9.1110.1020; MoreAttackers.cpp checks the same bytes):
// `cmp edx,-1; je; cmp edx,[rcx+0x50]; je; mov r8,[rcx+0x28]; mov [rcx+0x50],edx; mov eax,
// [clock]; mov [rcx+0x54],eax`. rcx the holder, edx the instruction, [holder+0x28] the brain.
constexpr uintptr_t kSetInstructionAt = 0xA84280;
constexpr uint8_t kSetInstruction[] = {0x83, 0xFA, 0xFF, 0x74, 0x4A, 0x3B, 0x51, 0x50, 0x74,
                                       0x45, 0x4C, 0x8B, 0x41, 0x28, 0x89, 0x51, 0x50, 0x8B,
                                       0x05, 0x5D, 0xAB, 0xA1, 0x00, 0x89, 0x41, 0x54};
constexpr uintptr_t kHolderBrain = 0x28;
// A person's melee brain (+0x699BD0 returns [person+0xA58]); its holders' list +0x190 (the
// first is the one the waves tell), +0x198 how many; a holder's instruction +0x50.
constexpr uintptr_t kPersonBrain = 0xA58, kBrainHolders = 0x190, kBrainHolderCount = 0x198,
                    kInstruction = 0x50;
constexpr uint64_t kSummaryMs = 10000, kWaitSayMs = 10000;

std::atomic<uint64_t> g_armAsk{0};
std::atomic<uintptr_t> g_brains[kDummies] = {};
std::atomic<uintptr_t> g_persons[kDummies] = {};
std::atomic<uint64_t> g_held{0};   // instructions turned to "hold back"
std::atomic<bool> g_hookTried{false};
safetyhook::MidHook g_hook;

// The game's thread's own.
Yard g_yard;
uint64_t g_lastSummary = 0, g_lastWaitSay = 0;
uint64_t g_heldSaid = 0;
bool g_attackSaid[kDummies] = {};

bool Read(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template <typename T>
T Get(uintptr_t address, T fallback) {
    T value{};
    return Read(address, &value, sizeof(T)) ? value : fallback;
}

uintptr_t Base() { return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)); }

// At SetInstruction's start: a dummy told to attack or close in is told to hold back.
void OnSetInstruction(SafetyHookContext& ctx) {
    const int32_t told = static_cast<int32_t>(ctx.rdx);
    if (told != kAttackNow && told != kCloseIn) return;
    const uintptr_t brain = Get<uintptr_t>(ctx.rcx + kHolderBrain, 0);
    if (!brain) return;
    for (const auto& b : g_brains) {
        if (b.load(std::memory_order_relaxed) == brain) {
            ctx.rdx = (ctx.rdx & ~0xFFFFFFFFull) | static_cast<uint32_t>(Held(told));
            g_held.fetch_add(1, std::memory_order_relaxed);
            return;
        }
    }
}

// The hold's hook, made the first time the yard starts (never while the yard is not used).
bool EnsureHook() {
    if (g_hook) return true;
    if (g_hookTried.exchange(true)) return false;
    const uintptr_t base = Base();
    if (!base || std::memcmp(reinterpret_cast<const void*>(base + kSetInstructionAt), kSetInstruction,
                             sizeof(kSetInstruction)) != 0) {
        Log("%s: the waves' SetInstruction (+0x%llX) is not as expected: the dummies CANNOT be held "
            "passive (they will fight)",
            kName, static_cast<unsigned long long>(kSetInstructionAt));
        return false;
    }
    g_hook = safetyhook::create_mid(reinterpret_cast<void*>(base + kSetInstructionAt), &OnSetInstruction);
    Log("%s: the hold's hook at SetInstruction (+0x%llX) %s", kName,
        static_cast<unsigned long long>(kSetInstructionAt), g_hook ? "is in" : "could NOT be made");
    return static_cast<bool>(g_hook);
}

void ClearDummies() {
    for (int i = 0; i < kDummies; ++i) {
        g_brains[i].store(0, std::memory_order_relaxed);
        g_persons[i].store(0, std::memory_order_relaxed);
        g_attackSaid[i] = false;
    }
}

// The spawn system's notes of the yard's members.
void TakeNotes(uint64_t now) {
    spawnsys::Note notes[spawnsys::Inbox::kSize];
    const int n = spawnsys::TakeNotes(spawnsys::Caller::Yard, notes, spawnsys::Inbox::kSize);
    for (int k = 0; k < n; ++k) {
        const spawnsys::Note& e = notes[k];
        const int post = g_yard.PostOf(e.member);
        if (post < 0) continue;
        switch (e.event) {
            case spawnsys::Event::Appeared: {
                g_yard.Appeared(e.member, e.person, now);
                const int32_t a = Get<int32_t>(e.person + animal::kArchetype, -1);
                const float* to = g_yard.post(post);
                Log("%s: dummy %d (%s %llX) appeared at (%.0f, %.0f), %.1f m from its post: led there",
                    kName, post + 1, animal::Name(a), static_cast<unsigned long long>(e.person), e.at[0],
                    e.at[1], std::hypot(e.at[0] - to[0], e.at[1] - to[1]) / 100.0);
                break;
            }
            case spawnsys::Event::Died:
                g_yard.Died(e.member, now);
                Log("%s: dummy %d fell (%u fallen so far): it comes back in %.0f s", kName, post + 1,
                    g_yard.falls(), kRespawnMs / 1000.0);
                break;
            case spawnsys::Event::RosterGone:
            case spawnsys::Event::NeverAppeared:
                g_yard.Lost(e.member, now);
                Log("%s: dummy %d %s: asked again in %.0f s", kName, post + 1, spawnsys::EventName(e.event),
                    kRetryMs / 1000.0);
                break;
            default:
                break;
        }
    }
}

// Each living dummy: its brain for the hook, led to its post; one that attacks anyway is logged.
void Keep() {
    for (int i = 0; i < kDummies; ++i) {
        const Slot& s = g_yard.slot(i);
        if (s.life != Life::Alive || !s.person) {
            g_brains[i].store(0, std::memory_order_relaxed);
            g_persons[i].store(0, std::memory_order_relaxed);
            continue;
        }
        const uintptr_t brain = Get<uintptr_t>(s.person + kPersonBrain, 0);
        if (brain) g_brains[i].store(brain, std::memory_order_relaxed);
        g_persons[i].store(s.person, std::memory_order_relaxed);
        roommove::Lead(s.person, g_yard.post(i));
        if (!brain || g_attackSaid[i]) continue;
        const int32_t holders = Get<int32_t>(brain + kBrainHolderCount, 0);
        const uintptr_t list = Get<uintptr_t>(brain + kBrainHolders, 0);
        const uintptr_t holder = holders > 0 && list ? Get<uintptr_t>(list, 0) : 0;
        const int32_t told = holder ? Get<int32_t>(holder + kInstruction, -9) : -9;
        if (told == kAttacking) {
            g_attackSaid[i] = true;
            Log("%s: dummy %d (%llX) ATTACKED anyway (its instruction is 4 without the waves' 3: an "
                "attack of its own; said once per dummy)",
                kName, i + 1, static_cast<unsigned long long>(s.person));
        }
    }
}

void Release(const char* why) {
    for (int i = 0; i < kDummies; ++i) {
        const Slot& s = g_yard.slot(i);
        if (!s.member) continue;
        const char* done = spawnsys::Release(s.member, "yard");
        Log("%s: dummy %d let go (%s): %s", kName, i + 1, why, done ? done : "?");
    }
}

void Summary(uint64_t now) {
    if (now - g_lastSummary < kSummaryMs) return;
    g_lastSummary = now;
    char line[256];
    int n = 0;
    for (int i = 0; i < kDummies; ++i) {
        const Slot& s = g_yard.slot(i);
        static const char* const kLife[] = {"empty", "waiting to appear", "up", "down"};
        n += std::snprintf(line + n, sizeof(line) - n, "%s%d %s (%u made)", i ? ", " : "", i + 1,
                           kLife[static_cast<int>(s.life)], s.made);
        if (n >= static_cast<int>(sizeof(line))) break;
    }
    const uint64_t held = g_held.load(std::memory_order_relaxed);
    Log("%s: running %.0f s: %s; %u fallen; %llu attack or close-in order(s) turned to hold back "
        "(%llu new); %u refusal(s)",
        kName, (now - g_yard.startedAt()) / 1000.0, line, g_yard.falls(), static_cast<unsigned long long>(held),
        static_cast<unsigned long long>(held - g_heldSaid), g_yard.refusals());
    g_heldSaid = held;
}

void Spawn(int post, const float jinAt[3], uint64_t now) {
    const char* why = "";
    int32_t donor = -1;
    const uintptr_t member = enemies::MakeCopyNear(jinAt, kHostNearCm, spawnsys::Caller::Yard,
                                                   spawnsys::Faction::Mongol, &DummyArchetype, &why, &donor);
    if (!member) {
        g_yard.Refused(post, now);
        if (now - g_lastWaitSay >= kWaitSayMs) {
            g_lastWaitSay = now;
            Log("%s: dummy %d not made: %s (the yard needs a living melee enemy of the game's within %.0f m "
                "of Jin; asked again every %.0f s)",
                kName, post + 1, why && *why ? why : "?", kHostNearCm / 100.0, kRetryMs / 1000.0);
        }
        return;
    }
    g_yard.Made(post, member, now);
    Log("%s: dummy %d asked through the spawn system: member %llX, a copy of a %s's entry (it appears "
        "where the game spawns it and is led to its post)",
        kName, post + 1, static_cast<unsigned long long>(member), animal::Name(donor));
}

}  // namespace

void Arm() {
    g_armAsk.store(GetTickCount64(), std::memory_order_relaxed);
    Log("%s: armed by the menu: the dummies come once Jin has been in the world for %.0f s", kName,
        kSettleMs / 1000.0);
}

bool IsDummy(uintptr_t person) {
    if (!person) return false;
    for (const auto& p : g_persons) {
        if (p.load(std::memory_order_relaxed) == person) return true;
    }
    return false;
}

void Tick(const float eye[3], float yaw, bool playing) {
    (void)eye;
    const uint64_t now = GetTickCount64();
    if (g_armAsk.exchange(0, std::memory_order_relaxed)) {
        if (g_yard.phase() == Phase::Running) Release("the yard is armed again");
        ClearDummies();
        g_yard.Arm(now);
    }
    if (g_yard.phase() == Phase::Off) return;
    In in;
    in.now = now;
    in.on = vrmainmenu::YardWanted();
    in.playing = playing;
    in.menuUp = vrmainmenu::MenuUp();
    in.yaw = yaw;
    const uintptr_t base = Base();
    in.jin = base ? Get<uintptr_t>(base + horde::kLocalHero, 0) : 0;
    float at[3] = {};
    in.jinAtKnown = in.jin && Read(in.jin + horde::kPlace, at, sizeof(at)) && std::isfinite(at[0]) &&
                    std::isfinite(at[1]);
    in.jinAt[0] = at[0];
    in.jinAt[1] = at[1];
    const Phase before = g_yard.phase();
    if (before == Phase::Running) TakeNotes(now);
    const Out out = g_yard.Step(in);
    if (out.event == Event::Started) {
        const bool held = EnsureHook();
        const float* c = g_yard.centre();
        Log("%s: STARTED (%s) at (%.0f, %.0f): %d posts %.0f m ahead, %.0f degrees apart; the dummies %s",
            kName, out.why, c[0], c[1], kDummies, kAheadCm / 100.0, kSpreadRad * 57.2958f,
            held ? "are held passive (attack and close-in orders become hold back)"
                 : "are NOT held (no hook): they will fight");
        g_lastSummary = now;
        g_heldSaid = g_held.load(std::memory_order_relaxed);
    } else if (out.event == Event::Ended) {
        Log("%s: ENDED (%s) after %.0f s, %u fallen", kName, out.why,
            before == Phase::Running ? (now - g_yard.startedAt()) / 1000.0 : 0.0, g_yard.falls());
        if (out.release) Release(out.why);
        ClearDummies();
        return;
    }
    if (g_yard.phase() != Phase::Running) return;
    if (out.spawn >= 0) Spawn(out.spawn, at, now);
    Keep();
    Summary(now);
}

}  // namespace tsv::practiceyard
