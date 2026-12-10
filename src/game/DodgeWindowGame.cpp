#include "game/DodgeWindowGame.h"

#include <windows.h>

#include <atomic>
#include <cstring>
#include <mutex>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "feature/Feature.h"
#include "game/DodgeWindow.h"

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

uintptr_t g_base = 0;
std::atomic<float> g_x{kDefault};
std::atomic<bool> g_ready{false};
std::atomic<int> g_lines{0};
safetyhook::MidHook g_widenHook, g_readHook, g_perfectHook, g_plainHook;
std::mutex g_seenLock;
Seen g_seen;

// This thread's last windows (the game computes and grades on the same thread, in one call).
struct Last {
    int impact = kNone, gameStart = kNone, widenedStart = kNone;
};
thread_local Last t_last;
struct Pending {
    bool set = false;
    int kind = -1, time = kNone, start = kNone, impact = kNone;
};
thread_local Pending t_pending;

void OnWiden(SafetyHookContext& ctx) {
    const int start = static_cast<int>(static_cast<uint32_t>(ctx.r14));
    const int impact = static_cast<int>(static_cast<uint32_t>(ctx.r15));
    const int widened = Widen(start, impact, g_x.load(std::memory_order_relaxed));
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
        g_widenHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kWidenAt), &OnWiden);
        g_readHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kRead.offset), &OnRead);
        g_perfectHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kPerfect.offset), &OnPerfect);
        g_plainHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kNotPerfect.offset), &OnPlain);
        if (!g_widenHook || !g_readHook || !g_perfectHook || !g_plainHook) {
            wrong = "a hook";
            g_widenHook = {};
            g_readHook = {};
            g_perfectHook = {};
            g_plainHook = {};
        }
    }
    g_ready.store(!wrong);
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

void Set(float x) {
    x = Clamp(x);
    const float was = g_x.exchange(x);
    if (was != x) {
        Log("dodge window: the game's perfect-dodge window x%.2f%s", x,
            g_ready.load() ? "" : " (NOT hooked: does nothing)");
    }
}

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::dodgewindow
