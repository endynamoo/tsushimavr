#include "game/DodgeWindowGame.h"
#include "core/PerfHook.h"  // perf/game-thread

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "feature/Feature.h"
#include "game/BlockHit.h"
#include "game/DodgeWindow.h"
#include "game/ParryWindow.h"

namespace tsv::dodgewindow {
namespace {

// All of game build v1053.9.1110.1020 (docs/DODGE-WINDOW.md).
struct Code {
    const char* name;
    uintptr_t offset;
    size_t size;
    uint8_t bytes[12];
};
// +0xB119E0, the player's branch: `cvttsd2si r14d, xmm7` (win[3]'s start, with Jin's
// PerfectDodgeWindowMod) then `mov edx, 0x20`, hooked. r14d the start, r15d the impact.
constexpr Code kWiden{"the perfect-dodge window", 0xB11C8F, 10, {0xF2, 0x44, 0x0F, 0x2C, 0xF7, 0xBA, 0x20, 0x00, 0x00, 0x00}};
constexpr uintptr_t kWidenAt = 0xB11C94;
// +0xB20F30 after +0xB119E0 answered: `mov eax, [rbp-0x29]; cmp [rdi+8], eax`, hooked (the
// windows are whole here; +0xB21148 later writes over win[4]); then `cmp dword [rdi], 3`.
constexpr Code kRead{"the dodge grade", 0xB21114, 12, {0x8B, 0x45, 0xD7, 0x39, 0x47, 0x08, 0x7C, 0xA5, 0x83, 0x3F, 0x03, 0x75}};
// Its two ends: `mov eax, 5` (perfect) and `mov eax, 4`, each followed by `jmp`.
constexpr Code kPerfect{"the perfect grade", 0xB21181, 6, {0xB8, 0x05, 0x00, 0x00, 0x00, 0xE9}};
constexpr Code kNotPerfect{"the plain grade", 0xB2118B, 6, {0xB8, 0x04, 0x00, 0x00, 0x00, 0xE9}};
constexpr int kWinFrom = 0x31;       // win[0] at rbp - 0x31 in +0xB20F30
constexpr int kRetInGrade = 0xC8;    // the return address at rsp + 0xC8 there (0xA0 + 5 pushes)
constexpr uintptr_t kAnnounceRet = 0xB14EE0;  // +0xB14F90's ask: Jin's dodge announced
constexpr uintptr_t kCheckRet = 0x8EA7B2;     // the game's "was it perfect" check
constexpr int kMostLines = 400;
// Parries. +0xB119E0 after both paths join: `xor r13d, r13d` (the non-player path) then
// `cmp dword [rbx+0x166C], 0`, hooked: ebp win[1]'s start (with Jin's PerfectParryWindowMod
// and the charm's share), r15d the impact, r13 the defender (0 on the other path).
constexpr Code kParryWiden{"the perfect-parry window", 0xB11D4B, 10, {0x45, 0x33, 0xED, 0x83, 0xBB, 0x6C, 0x16, 0x00, 0x00, 0x00}};
constexpr uintptr_t kParryWidenAt = 0xB11D4E;
constexpr uintptr_t kPlayer = 0x34DBC30;  // the player's person (+0x8E8A30 compares it)
constexpr uintptr_t kGameTime = 0x149EDF4;  // the game's clock, 1/1440 s
// The parry grade +0x86F0F0, the guard's start (ebx) inside [win[0], win[4]]: perfect
// (`mov r12d, [rbp-0x41]; mov esi, 1`) or not (`mov r12d, [rbp-0x41]; xor ebx, ebx`). win[0] at
// rbp - 0x11 (win[1] - 0xD, win[4] - 0x1); r13 the attacker's weapon.
constexpr Code kParryPerfect{"the perfect parry grade", 0x86F308, 9, {0x44, 0x8B, 0x65, 0xBF, 0xBE, 0x01, 0x00, 0x00, 0x00}};
constexpr Code kParryPlain{"the plain parry grade", 0x86F316, 8, {0x44, 0x8B, 0x65, 0xBF, 0x33, 0xDB, 0x8B, 0xF3}};
constexpr int kParryWinFrom = 0x11;
// The mod's perfect made the game's (ParryWindow.h ForcedStart), and the grade's path in the log
// (live 2026-12-10: none of the grade lines above ever came). +0x86F2DA `cmp ebx, [rbp-0x11]; jl`:
// ebx the guard's start, the windows just computed: hooked, ebx moved into the perfect window for
// an attack the mod judged perfect. Probes: the grade's start (+0x86F0F0, the 5th argument the
// defender's person), Jin's guard up and the attack blockable (+0x86F21A), no Reversal
// permission (+0x86F27B), no window from +0xB119E0 (+0x86F2D1).
constexpr Code kForce{"the parry grade's window test", 0x86F2DA, 5, {0x3B, 0x5D, 0xEF, 0x7C, 0x44}};
constexpr Code kGradeStart{"the parry grade", 0x86F0F0, 10, {0x40, 0x55, 0x53, 0x57, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57}};
constexpr Code kGuardUp{"Jin's guard in the grade", 0x86F21A, 7, {0x49, 0x8B, 0x8E, 0x70, 0x16, 0x00, 0x00}};
// +0x86F1F8 `mov r8, r15; mov rdx, rbx; mov rcx, r13` then `call +0x87AA70` (the blockable test):
// reached only with Jin's guard tag 0x25BD552CE3D14B on (+0x86F19B), before the attack's own
// unblockable test. With +0x86F21A after it, an attack never past here is unblockable.
constexpr Code kGuardTag{"Jin's guard tag in the grade", 0x86F1F8, 9, {0x4D, 0x8B, 0xC7, 0x48, 0x8B, 0xD3, 0x49, 0x8B, 0xCD}};
constexpr Code kNoReversal{"no Reversal permission", 0x86F27B, 5, {0x44, 0x8B, 0x65, 0xBF, 0xE9}};
constexpr Code kNoWindow{"no parry window", 0x86F2D1, 5, {0x44, 0x8B, 0x65, 0xBF, 0xE9}};
constexpr int kMostProbeLines = 300;
// +0x8E87A0(person, id): does he hold this permission (HitLog.cpp's bytes). 0x2A PerfectReversal,
// 0x2B PerfectDodge: the techniques, read once for the log (the cause of "perfect from -1").
constexpr uintptr_t kHasPermission = 0x8E87A0;
constexpr uint8_t kHasPermissionBytes[12] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57,
                                             0x48, 0x83, 0xEC, 0x20, 0x8B, 0xFA};
using HasPermissionFn = bool (*)(uintptr_t person, int id);
bool g_hasPermissionReady = false;
std::atomic<int> g_techniquesSaid{-1};  // the last (0x2A, 0x2B) pair logged, -1 none
constexpr int kMostAnswerLines = 400;
std::atomic<int> g_answerLines{0};
constexpr int kMostParryLines = 400;

uintptr_t g_base = 0;
std::atomic<float> g_x{kDefault};
std::atomic<float> g_least{0.0f};  // dodge_least, s
std::atomic<bool> g_ready{false};
std::atomic<bool> g_parryReady{false};
std::atomic<int> g_lines{0};
safetyhook::MidHook g_widenHook, g_readHook, g_perfectHook, g_plainHook;
safetyhook::MidHook g_parryWidenHook, g_parryPerfectHook, g_parryPlainHook;
safetyhook::MidHook g_forceHook, g_gradeStartHook, g_guardUpHook, g_noReversalHook, g_noWindowHook;
safetyhook::MidHook g_guardTagHook;
std::atomic<bool> g_forceReady{false};
std::atomic<int> g_probeLines{0};
Seen g_probeSeen;  // under g_seenLock
std::atomic<int> g_parryLines{0};
Seen g_parrySeen;  // under g_seenLock
std::mutex g_seenLock;
Seen g_seen;

// This thread's last windows (the game computes and grades on the same thread, in one call).
struct Last {
    int impact = kNone, gameStart = kNone, widenedStart = kNone;
};
thread_local Last t_last;
thread_local Last t_lastParry;
struct Pending {
    bool set = false;
    int kind = -1, time = kNone, start = kNone, impact = kNone;
};
thread_local Pending t_pending;

void OnWiden(SafetyHookContext& ctx) {
    const int start = static_cast<int>(static_cast<uint32_t>(ctx.r14));
    const int impact = static_cast<int>(static_cast<uint32_t>(ctx.r15));
    const int widened = WidenAtLeast(start, impact, g_x.load(std::memory_order_relaxed),
                                     g_least.load(std::memory_order_relaxed));
    t_last = Last{impact, start, widened};
    if (widened != start) {
        ctx.r14 = (ctx.r14 & 0xFFFFFFFF00000000ull) | static_cast<uint32_t>(widened);
    }
}

void OnRead(SafetyHookContext& ctx) {
    t_pending = Pending{};
    // Both are read by the game itself at this very place ([rdi], [rdi+8], [rbp-0x29]): its own
    // stack frame and the event it was handed. No VirtualQuery: this runs for every grade.
    const uintptr_t event = ctx.rdi;
    const uintptr_t win = ctx.rbp - kWinFrom;
    if (event < 0x10000) return;
    int w[5];
    std::memcpy(w, reinterpret_cast<const void*>(win), sizeof(w));
    t_pending.set = true;
    t_pending.kind = *reinterpret_cast<const int*>(event);
    t_pending.time = *reinterpret_cast<const int*>(event + 8);
    t_pending.start = w[3];
    t_pending.impact = w[4];
}

void OnGrade(SafetyHookContext& ctx, bool perfect) {
    const Pending p = t_pending;
    t_pending = Pending{};
    if (!p.set || p.kind != 3 || p.start == kNone) return;  // not a dodge, or no perfect dodge
    // Its slow motion follows, the game's or the mod's (PerfectSlow.h).
    if (perfect) blockhit::NoteDodgePerfect(p.time);
    if (g_lines.load(std::memory_order_relaxed) >= kMostLines) return;
    // The grade's own frame: its return address (0xA0 of locals and five pushes above rsp).
    const uintptr_t ret = *reinterpret_cast<const uintptr_t*>(ctx.rsp + kRetInGrade);
    const uintptr_t caller = ret >= g_base ? ret - g_base : ret;
    {
        std::lock_guard lock(g_seenLock);
        if (!g_seen.First(ctx.rsi, p.time, caller)) return;
    }
    if (g_lines.fetch_add(1, std::memory_order_relaxed) >= kMostLines) return;
    Grade g;
    g.perfect = perfect;
    g.time = p.time;
    g.start = p.start;
    g.impact = p.impact;
    g.x = g_x.load(std::memory_order_relaxed);
    if (t_last.impact == p.impact) {
        g.gameStart = t_last.gameStart;
        g.widenedStart = t_last.widenedStart;
    }
    char words[200];
    Describe(g, words, sizeof(words));
    const char* who = caller == kAnnounceRet ? "Jin's dodge announced"
                      : caller == kCheckRet  ? "the game's perfect-dodge check"
                                             : nullptr;
    if (who) {
        Log("dodge: %s; %s; attacker %llX", words, who, static_cast<unsigned long long>(ctx.rsi));
    } else {
        Log("dodge: %s; asked from +0x%llX; attacker %llX", words, static_cast<unsigned long long>(caller),
            static_cast<unsigned long long>(ctx.rsi));
    }
}

void OnParryWiden(SafetyHookContext& ctx) {
    const uintptr_t defender = ctx.r13;
    if (!defender || defender != *reinterpret_cast<const uintptr_t*>(g_base + kPlayer)) return;
    const int start = static_cast<int>(static_cast<uint32_t>(ctx.rbp));
    const int impact = static_cast<int>(static_cast<uint32_t>(ctx.r15));
    const int widened = Widen(start, impact, parrywindow::X());
    t_lastParry = Last{impact, start, widened};
    if (widened != start) {
        ctx.rbp = (ctx.rbp & 0xFFFFFFFF00000000ull) | static_cast<uint32_t>(widened);
    }
}

void SayAnswers();

void OnParryGrade(SafetyHookContext& ctx, bool perfect) {
    // A perfect the mod judged: the game's answer (perfect, or the plain parry after all).
    parrywindow::PerfectIntents().Mark(ctx.r13, GetTickCount64(),
                                        perfect ? parrywindow::Outcome::Perfect : parrywindow::Outcome::Plain);
    SayAnswers();
    // The grade's own frame: win[] the game just read at this place.
    int w[5];
    std::memcpy(w, reinterpret_cast<const void*>(ctx.rbp - kParryWinFrom), sizeof(w));
    if (w[1] == kNone) return;  // no perfect parry for him (no permission 0x2A)
    if (g_parryLines.load(std::memory_order_relaxed) >= kMostParryLines) return;
    const int time = static_cast<int>(static_cast<uint32_t>(ctx.rbx));
    {
        std::lock_guard lock(g_seenLock);
        if (!g_parrySeen.First(ctx.r13, time, 0)) return;
    }
    if (g_parryLines.fetch_add(1, std::memory_order_relaxed) >= kMostParryLines) return;
    Grade g;
    g.perfect = perfect;
    g.time = time;
    g.start = w[1];
    g.impact = w[4];
    g.x = parrywindow::X();
    if (t_lastParry.impact == w[4]) {
        g.gameStart = t_lastParry.gameStart;
        g.widenedStart = t_lastParry.widenedStart;
    }
    char words[200];
    Describe(g, words, sizeof(words));
    Log("parry: %s; the guard's start, the attacker's weapon %llX", words,
        static_cast<unsigned long long>(ctx.r13));
}

uintptr_t Player() { return *reinterpret_cast<const uintptr_t*>(g_base + kPlayer); }
int GameNow() { return *reinterpret_cast<const int*>(g_base + kGameTime); }

// One line per attack the mod judged perfect: did the game make it its own perfect parry?
void SayAnswers() {
    parrywindow::Intents::Answer a;
    while (parrywindow::PerfectIntents().NextAnswer(GetTickCount64(), &a)) {
        if (g_answerLines.fetch_add(1, std::memory_order_relaxed) >= kMostAnswerLines) continue;
        if (a.yes) {
            Log("parry: perfect (mod) -> the game's perfect: yes (%s); the attacker's weapon %llX",
                a.granted ? "its perfect window granted by the mod: Jin has no Perfect Parry technique "
                            "(permission 0x2A), so the game gave none"
                          : "inside the game's own perfect window",
                static_cast<unsigned long long>(a.weapon));
        } else {
            Log("parry: perfect (mod) -> the game's perfect: no (%s); the attacker's weapon %llX",
                parrywindow::WhyNot(a.outcome, a.byMod, a.hit, a.late), static_cast<unsigned long long>(a.weapon));
        }
    }
}

// Jin's perfect techniques, logged when first seen and on a change (the game's grade thread).
void SayTechniques(uintptr_t person) {
    if (!g_hasPermissionReady || !person) return;
    const auto has = reinterpret_cast<HasPermissionFn>(g_base + kHasPermission);
    const int now = (has(person, 0x2A) ? 1 : 0) | (has(person, 0x2B) ? 2 : 0);
    if (g_techniquesSaid.exchange(now, std::memory_order_relaxed) == now) return;
    Log("parry: Jin's techniques: Perfect Parry (permission 0x2A PerfectReversal) %s, Perfect Dodge "
        "(0x2B) %s%s",
        (now & 1) ? "LEARNED" : "NOT learned", (now & 2) ? "LEARNED" : "NOT learned",
        (now & 1) ? "" : ": the game gives him no perfect-parry window (win[1] -14400); a perfect the "
                         "mod judges gets one granted for that attack");
}

// One probe line per attacker weapon, step and second.
void Probe(uintptr_t weapon, int step, const char* what) {
    if (g_probeLines.load(std::memory_order_relaxed) >= kMostProbeLines) return;
    const int second = static_cast<int>(GetTickCount64() / 1000);
    {
        std::lock_guard lock(g_seenLock);
        if (!g_probeSeen.First(weapon, second, static_cast<uintptr_t>(step))) return;
    }
    if (g_probeLines.fetch_add(1, std::memory_order_relaxed) >= kMostProbeLines) return;
    Log("parry grade: the attack of weapon %llX on Jin: %s", static_cast<unsigned long long>(weapon), what);
}

void OnGradeStart(SafetyHookContext& ctx) {
    const uintptr_t person = *reinterpret_cast<const uintptr_t*>(ctx.rsp + 0x28);
    if (!person || person != Player()) return;
    parrywindow::PerfectIntents().Mark(ctx.rcx, GetTickCount64(), parrywindow::Outcome::Graded);
    SayAnswers();
    Probe(ctx.rcx, 0, ctx.r9 ? "graded (step 1 of 3: next, is his guard up?)" : "graded with no defender: a miss");
    if (ctx.r9) blockhit::NoteAttackComing(ctx.rcx);  // its weapon followed before its hit (BlockHit.h)
}

void OnGuardTag(SafetyHookContext& ctx) {
    if (ctx.r14 != Player()) return;
    parrywindow::PerfectIntents().Mark(ctx.r13, GetTickCount64(), parrywindow::Outcome::GuardUp);
}

void OnGuardUp(SafetyHookContext& ctx) {
    if (ctx.r14 != Player()) return;
    parrywindow::PerfectIntents().Mark(ctx.r13, GetTickCount64(), parrywindow::Outcome::Blockable);
    Probe(ctx.r13, 1, "his guard is up and the attack blockable (step 2: the parry window)");
}

void OnNoReversal(SafetyHookContext& ctx) {
    if (ctx.r14 != Player()) return;
    Probe(ctx.r13, 2, "a block only: he may not parry (no Reversal permission)");
}

void OnNoWindow(SafetyHookContext& ctx) {
    if (ctx.r14 != Player()) return;
    // No strike time for the attack (+0xB20D00 -14400): the game gives no parry at all (esi -1).
    // For an attack the mod judged perfect: esi 1, the perfect branch's own (+0x86F30C), which
    // goes on to +0x86F3AE as this path does.
    auto& intents = parrywindow::PerfectIntents();
    const uint64_t tick = GetTickCount64();
    if (intents.Claim(ctx.r13, tick, kNone, GameNow())) {
        ctx.rsi = (ctx.rsi & 0xFFFFFFFF00000000ull) | 1u;
        intents.Mark(ctx.r13, tick, parrywindow::Outcome::Forced, true);
        Probe(ctx.r13, 3, "no parry window (+0xB119E0 said no), but the mod judged it perfect: the game's perfect");
        return;
    }
    intents.Mark(ctx.r13, tick, parrywindow::Outcome::NoWindow);
    Probe(ctx.r13, 3, "a block only: no parry window (+0xB119E0 said no)");
}

void OnForce(SafetyHookContext& ctx) {
    if (ctx.r14 != Player()) return;
    int w[5];
    std::memcpy(w, reinterpret_cast<const void*>(ctx.rbp - kParryWinFrom), sizeof(w));
    SayTechniques(ctx.r14);
    const int start = static_cast<int>(static_cast<uint32_t>(ctx.rbx));
    const int now = GameNow();
    auto& intents = parrywindow::PerfectIntents();
    const uint64_t tick = GetTickCount64();
    // The judgment stands for this attack's grades (the game grades one attack several times),
    // not taken by the first: bound to its strike (w[4]).
    const bool intent = intents.Claim(ctx.r13, tick, w[4], now);
    const parrywindow::Forced f = parrywindow::ForceGrade(start, w, intent);
    const int forced = f.start;
    if (forced != start) {
        ctx.rbx = (ctx.rbx & 0xFFFFFFFF00000000ull) | static_cast<uint32_t>(forced);
    }
    if (f.granted) {
        // win[1] in the grade's frame (rbp - 0xD), read next at +0x86F2E4.
        const int from = f.perfectFrom;
        std::memcpy(reinterpret_cast<void*>(ctx.rbp - kParryWinFrom + 4), &from, sizeof(from));
    }
    if (intent) {
        const bool in = f.how == parrywindow::Force::Kept || f.how == parrywindow::Force::Moved;
        intents.Mark(ctx.r13, tick, in ? parrywindow::Outcome::Forced : parrywindow::Outcome::NoWindow, f.granted);
    }
    char what[360];
    const auto at = [&](int t) { return t == kNone ? -1.0f : Seconds(static_cast<long long>(w[4]) - t); };
    std::snprintf(what, sizeof(what),
                  "the window test (step 3): his guard started %.3f s before the strike (parry from "
                  "%.3f, perfect from %.3f, now %.3f before); %s",
                  at(start), at(w[0]), at(w[1]), at(now),
                  !intent                                   ? "no perfect judged by the mod"
                  : f.how == parrywindow::Force::NoWindow   ? "the mod judged it perfect, but no parry window now: left"
                  : f.granted && f.how == parrywindow::Force::Moved
                      ? "the mod judged it perfect: a perfect window granted (no technique) and the guard's start put in it"
                  : f.granted                               ? "the mod judged it perfect: a perfect window granted (no technique)"
                  : f.how == parrywindow::Force::Moved      ? "the mod judged it perfect: the guard's start put inside the perfect window"
                                                            : "the mod judged it perfect, already inside the perfect window");
    Probe(ctx.r13, 4, what);
}

void OnParryPerfect(SafetyHookContext& ctx) { OnParryGrade(ctx, true); }
void OnParryPlain(SafetyHookContext& ctx) { OnParryGrade(ctx, false); }

void OnPerfect(SafetyHookContext& ctx) { OnGrade(ctx, true); }
void OnPlain(SafetyHookContext& ctx) { OnGrade(ctx, false); }

void Install(uintptr_t base) {
    g_base = base;
    const char* wrong = nullptr;
    for (const Code* c : {&kWiden, &kRead, &kPerfect, &kNotPerfect}) {
        if (!wrong && std::memcmp(reinterpret_cast<const void*>(base + c->offset), c->bytes, c->size) != 0) {
            wrong = c->name;
        }
    }
    if (!wrong) {
        g_widenHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kWidenAt), TSV_PERF_MID(OnWiden, "DodgeWindowGame: OnWiden"));
        g_readHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kRead.offset), TSV_PERF_MID(OnRead, "DodgeWindowGame: OnRead"));
        g_perfectHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kPerfect.offset), TSV_PERF_MID(OnPerfect, "DodgeWindowGame: OnPerfect"));
        g_plainHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kNotPerfect.offset), TSV_PERF_MID(OnPlain, "DodgeWindowGame: OnPlain"));
        if (!g_widenHook || !g_readHook || !g_perfectHook || !g_plainHook) {
            wrong = "a hook";
            g_widenHook = {};
            g_readHook = {};
            g_perfectHook = {};
            g_plainHook = {};
        }
    }
    g_ready.store(!wrong);
    // Parries: their own hooks, their own check (a dodge's still work without them).
    const char* parryWrong = nullptr;
    for (const Code* c : {&kParryWiden, &kParryPerfect, &kParryPlain}) {
        if (!parryWrong && std::memcmp(reinterpret_cast<const void*>(base + c->offset), c->bytes, c->size) != 0) {
            parryWrong = c->name;
        }
    }
    if (!parryWrong) {
        g_parryWidenHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kParryWidenAt), TSV_PERF_MID(OnParryWiden, "DodgeWindowGame: OnParryWiden"));
        g_parryPerfectHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kParryPerfect.offset), TSV_PERF_MID(OnParryPerfect, "DodgeWindowGame: OnParryPerfect"));
        g_parryPlainHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kParryPlain.offset), TSV_PERF_MID(OnParryPlain, "DodgeWindowGame: OnParryPlain"));
        if (!g_parryWidenHook || !g_parryPerfectHook || !g_parryPlainHook) {
            parryWrong = "a hook";
            g_parryWidenHook = {};
            g_parryPerfectHook = {};
            g_parryPlainHook = {};
        }
    }
    g_parryReady.store(!parryWrong);
    // The mod's perfect made the game's, and the probes: their own check.
    const char* forceWrong = nullptr;
    for (const Code* c : {&kForce, &kGradeStart, &kGuardUp, &kNoReversal, &kNoWindow, &kGuardTag}) {
        if (!forceWrong && std::memcmp(reinterpret_cast<const void*>(base + c->offset), c->bytes, c->size) != 0) {
            forceWrong = c->name;
        }
    }
    if (!forceWrong) {
        g_forceHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kForce.offset), TSV_PERF_MID(OnForce, "DodgeWindowGame: OnForce"));
        g_gradeStartHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kGradeStart.offset), TSV_PERF_MID(OnGradeStart, "DodgeWindowGame: OnGradeStart"));
        g_guardUpHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kGuardUp.offset), TSV_PERF_MID(OnGuardUp, "DodgeWindowGame: OnGuardUp"));
        g_noReversalHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kNoReversal.offset), TSV_PERF_MID(OnNoReversal, "DodgeWindowGame: OnNoReversal"));
        g_noWindowHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kNoWindow.offset), TSV_PERF_MID(OnNoWindow, "DodgeWindowGame: OnNoWindow"));
        g_guardTagHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kGuardTag.offset), TSV_PERF_MID(OnGuardTag, "DodgeWindowGame: OnGuardTag"));
        if (!g_forceHook || !g_gradeStartHook || !g_guardUpHook || !g_noReversalHook || !g_noWindowHook ||
            !g_guardTagHook) {
            forceWrong = "a hook";
            g_forceHook = {};
            g_gradeStartHook = {};
            g_guardUpHook = {};
            g_noReversalHook = {};
            g_noWindowHook = {};
            g_guardTagHook = {};
        }
    }
    g_forceReady.store(!forceWrong);
    g_hasPermissionReady =
        std::memcmp(reinterpret_cast<const void*>(base + kHasPermission), kHasPermissionBytes, sizeof(kHasPermissionBytes)) == 0;
    Log("parry window: the mod's perfect as the game's, and the grade's probes: %s%s",
        forceWrong ? "NOT as expected: " : "hooked (+0x86F2DA; +0x86F0F0, +0x86F1F8, +0x86F21A, +0x86F27B, +0x86F2D1)",
        forceWrong ? forceWrong : "");
    if (parryWrong) {
        Log("parry window: the game's perfect-parry window code NOT as expected (%s): parry_window "
            "eases the mod's own grades only",
            parryWrong);
    } else {
        Log("parry window: the game's perfect-parry window found (+0xB119E0, win[1]); x%.2f",
            parrywindow::X());
    }
    if (wrong) {
        Log("dodge window: the game's perfect-dodge window code NOT as expected (%s): dodge_window "
            "does nothing",
            wrong);
    } else {
        Log("dodge window: the game's perfect-dodge window found (+0xB119E0, win[3]); x%.2f",
            g_x.load(std::memory_order_relaxed));
    }
}

void Remove() {
    g_ready.store(false);
    g_parryReady.store(false);
    g_forceReady.store(false);
    g_forceHook = {};
    g_gradeStartHook = {};
    g_guardUpHook = {};
    g_noReversalHook = {};
    g_noWindowHook = {};
    g_guardTagHook = {};
    g_parryWidenHook = {};
    g_parryPerfectHook = {};
    g_parryPlainHook = {};
    g_widenHook = {};
    g_readHook = {};
    g_perfectHook = {};
    g_plainHook = {};
}

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "dodgewindow"; }
    bool Install(const feature::InstallCtx& c) override {
        dodgewindow::Install(c.base);
        return true;
    }
    void Remove() override { dodgewindow::Remove(); }
};
TableRowFeature g_tableRow;

}  // namespace

void Set(float x, float least) {
    x = Clamp(x);
    least = std::isfinite(least) ? std::fmin(std::fmax(least, 0.0f), 0.5f) : 0.0f;
    const float was = g_x.exchange(x);
    const float wasLeast = g_least.exchange(least);
    if (was != x || wasLeast != least) {
        Log("dodge window: the game's perfect-dodge window x%.2f, at least %.3f s%s", x, least,
            g_ready.load() ? "" : " (NOT hooked: does nothing)");
    }
}

void SetParry(float x, float perfectSpeed) {
    x = parrywindow::Clamp(x);
    perfectSpeed = std::isfinite(perfectSpeed) ? std::fmin(std::fmax(perfectSpeed, 0.0f), 5000.0f)
                                               : parrywindow::kPerfectSpeed;
    const float was = parrywindow::Factor().exchange(x);
    const float wasSpeed = parrywindow::PerfectSpeedNow().exchange(perfectSpeed);
    static bool said = false;
    if (!said || was != x || wasSpeed != perfectSpeed) {
        said = true;
        Log("parry window: perfect parries: the game's window x%.2f%s; the mod's perfect from "
            "%.0f cm/s (0: each file's own, /%.2f), turns /%.2f, angles x%.2f; a perfect the mod "
            "judged is the game's perfect when it grades that attack (%s)",
            x, g_parryReady.load() ? "" : " (NOT hooked)", perfectSpeed, x, x, x,
            g_forceReady.load() ? "hooked" : "NOT hooked");
    }
}

feature::Feature& TableRow() { return g_tableRow; }

void NoteParryPerfect(uintptr_t weapon, bool byMod, bool late) {
    parrywindow::PerfectIntents().NoteAgain(weapon, GetTickCount64(), byMod, late);
    if (g_forceReady.load(std::memory_order_relaxed)) SayAnswers();
}

void NoteParryHit(uintptr_t weapon) { parrywindow::PerfectIntents().NoteHit(weapon, GetTickCount64()); }

bool ParryGradesHooked() { return g_forceReady.load(std::memory_order_relaxed); }

bool ParryAttackComing(uintptr_t weapon) {
    return ParryGradesHooked() && parrywindow::AttackComing(parrywindow::PerfectIntents().Seen(weapon, GetTickCount64()));
}

bool ParryGuardSeen(uintptr_t weapon) {
    return parrywindow::GuardSeen(parrywindow::PerfectIntents().Seen(weapon, GetTickCount64()));
}

bool ParryGamePerfectPending(uint64_t holdMs) {
    return ParryGradesHooked() && parrywindow::PerfectIntents().ForcedPending(GetTickCount64(), holdMs);
}

const char* ParryGradeSoFar(uintptr_t weapon) {
    const parrywindow::Outcome o = parrywindow::PerfectIntents().Seen(weapon, GetTickCount64());
    return o == parrywindow::Outcome::Waiting ? "no grade of it since the judgment"
           : o == parrywindow::Outcome::Graded ? "every grade found his guard down"
           : o == parrywindow::Outcome::GuardUp ? "the attack is unblockable"
                                                : "his guard seen";
}

}  // namespace tsv::dodgewindow
