#include "game/SneakNotice.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstring>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "feature/Feature.h"
#include "game/IntroHorde.h"
#include "game/Sneak.h"

namespace tsv::sneak {
namespace {

// The awareness meter of an onlooker for one target lives in a record (rbx below): the target
// at +0x70, the meter (0 to 1) at +0xA8, which senses are on at +0x98/+0x99 (sight) and +0x9A
// (the other sense). Two update paths fill it the same way (aware.cpp):
//   rate = max(sight rate +0x94EAE0, other sense's rate +0x94F0D0)      (per second, >= 0)
//   mulss xmm6,[dt +0x149EDF8]; addss xmm6,[rbx+0xA8]; ...; call +0x94F5E0 (clamp, store)
// The hooks are at the mulss, where xmm6 is the rate and rbx the record: the rate is scaled
// there, before dt. docs/RE-NOTES.md "Enemy awareness".
struct Site {
    uintptr_t at;       // the hook: mulss xmm6,[dt]
    uintptr_t checkAt;  // from the first rate's call to the meter's add
    uint8_t check[69];
};
constexpr Site kSites[] = {
    // +0x95413D's path: mov r8d,ebp; mov rdx,rbx; mov rcx,rdi; call +0x94EAE0;
    // comiss xmm0,xmm6; jb; movaps xmm6,xmm0; cmp byte [rbx+0x9A],0; je; mov r8d,ebp;
    // mov rdx,rbx; mov rcx,rdi; call +0x94F0D0; comiss xmm6,xmm0; ja; movaps xmm6,xmm0;
    // mulss xmm6,[dt]; addss xmm6,[rbx+0xA8]
    {0x9541DA, 0x9541A5,
     {0x44, 0x8B, 0xC5, 0x48, 0x8B, 0xD3, 0x48, 0x8B, 0xCF, 0xE8, 0x2D, 0xA9, 0xFF, 0xFF,
      0x0F, 0x2F, 0xC6, 0x72, 0x03, 0x0F, 0x28, 0xF0, 0x80, 0xBB, 0x9A, 0x00, 0x00, 0x00,
      0x00, 0x74, 0x16, 0x44, 0x8B, 0xC5, 0x48, 0x8B, 0xD3, 0x48, 0x8B, 0xCF, 0xE8, 0xFE,
      0xAE, 0xFF, 0xFF, 0x0F, 0x2F, 0xF0, 0x77, 0x03, 0x0F, 0x28, 0xF0, 0xF3, 0x0F, 0x59,
      0x35, 0x16, 0xAC, 0xB4, 0x00, 0xF3, 0x0F, 0x58, 0xB3, 0xA8, 0x00, 0x00, 0x00}},
    // +0x9593FF's path: the same with esi for the sense.
    {0x959461, 0x95942C,
     {0x44, 0x8B, 0xC6, 0x48, 0x8B, 0xD3, 0x48, 0x8B, 0xCF, 0xE8, 0xA6, 0x56, 0xFF, 0xFF,
      0x0F, 0x2F, 0xC6, 0x72, 0x03, 0x0F, 0x28, 0xF0, 0x80, 0xBB, 0x9A, 0x00, 0x00, 0x00,
      0x00, 0x74, 0x16, 0x44, 0x8B, 0xC6, 0x48, 0x8B, 0xD3, 0x48, 0x8B, 0xCF, 0xE8, 0x77,
      0x5C, 0xFF, 0xFF, 0x0F, 0x2F, 0xF0, 0x77, 0x03, 0x0F, 0x28, 0xF0, 0xF3, 0x0F, 0x59,
      0x35, 0x8F, 0x59, 0xB4, 0x00, 0xF3, 0x0F, 0x58, 0xB3, 0xA8, 0x00, 0x00, 0x00}},
};
constexpr size_t kSiteCount = sizeof(kSites) / sizeof(kSites[0]);
constexpr uintptr_t kRecordTarget = 0x70;

uintptr_t g_base = 0;
SafetyHookMid g_hooks[kSiteCount];
std::atomic<float> g_notice{0.5f};
std::atomic<bool> g_crouched{false};
std::atomic<uint64_t> g_crouchMs{0};
std::atomic<uint64_t> g_scaled{0};
std::atomic<uint64_t> g_lastLog{0};
std::atomic<uint64_t> g_forceUntil{0};
std::atomic<uint64_t> g_forced{0};

bool Matches(uintptr_t offset, const uint8_t* bytes, size_t size) {
    return std::memcmp(reinterpret_cast<const void*>(g_base + offset), bytes, size) == 0;
}

// The AI's threads: atomics only.
void OnRate(safetyhook::Context& ctx) {
    const uint64_t now = GetTickCount64();
    // The challenge's call (ForceNoticeUntil): any enemy filling a meter for Jin fills it fast.
    if (now < g_forceUntil.load(std::memory_order_relaxed) && ctx.rbx >= 0x10000) {
        const uintptr_t hero = *reinterpret_cast<const volatile uintptr_t*>(g_base + horde::kLocalHero);
        const uintptr_t who = *reinterpret_cast<const uintptr_t*>(ctx.rbx + kRecordTarget);
        if (hero != 0 && who == hero && ctx.xmm6.f32[0] < kForceRate) {
            ctx.xmm6.f32[0] = kForceRate;
            g_forced.fetch_add(1, std::memory_order_relaxed);
            return;
        }
    }
    const float notice = g_notice.load(std::memory_order_relaxed);
    if (!(notice < 1.0f)) return;
    if (!CrouchFresh(g_crouched.load(std::memory_order_relaxed),
                     g_crouchMs.load(std::memory_order_relaxed), now)) {
        return;
    }
    // Jin: the game's local hero (a global of the image, always readable).
    const uintptr_t jin = *reinterpret_cast<const volatile uintptr_t*>(g_base + horde::kLocalHero);
    if (jin == 0 || ctx.rbx < 0x10000) return;
    // The record was just read by the game (+0x98 to +0x9A): its target is readable.
    const uintptr_t target = *reinterpret_cast<const uintptr_t*>(ctx.rbx + kRecordTarget);
    const float rate = ctx.xmm6.f32[0];
    const float scaled = NoticeRate(rate, notice, true, target == jin);
    if (scaled == rate) return;
    ctx.xmm6.f32[0] = scaled;
    const uint64_t count = g_scaled.fetch_add(1, std::memory_order_relaxed) + 1;
    uint64_t last = g_lastLog.load(std::memory_order_relaxed);
    if (now - last >= 1000 && g_lastLog.compare_exchange_strong(last, now)) {
        Log("sneak: notice %.2f: an enemy's awareness of crouched Jin fills at %.3f/s, not "
            "%.3f/s (%llu scaled so far)",
            notice, scaled, rate, static_cast<unsigned long long>(count));
    }
}

}  // namespace

void InstallNotice(uintptr_t base) {
    g_base = base;
    int made = 0;
    for (size_t i = 0; i < kSiteCount; ++i) {
        if (Matches(kSites[i].checkAt, kSites[i].check, sizeof(kSites[i].check))) {
            g_hooks[i] =
                safetyhook::create_mid(reinterpret_cast<void*>(base + kSites[i].at), &OnRate);
        }
        made += g_hooks[i] ? 1 : 0;
    }
    Log("sneak: notice hooks at +0x%llX and +0x%llX (the enemies' awareness fill, rate times "
        "dt): %d of 2 installed%s",
        static_cast<unsigned long long>(kSites[0].at),
        static_cast<unsigned long long>(kSites[1].at), made,
        made ? "" : " (the game's code differs): notice changes nothing");
}

void ForceNoticeUntil(uint64_t untilMs) {
    const uint64_t before = g_forced.exchange(0, std::memory_order_relaxed);
    g_forceUntil.store(untilMs, std::memory_order_relaxed);
    Log("sneak: the challenge's call: enemies watching Jin spot him at %.1f/s for %.1f s "
        "(%llu meters filled fast by the last call)",
        static_cast<double>(kForceRate), static_cast<double>(untilMs - GetTickCount64()) / 1000.0,
        static_cast<unsigned long long>(before));
}

void RemoveNotice() {
    for (auto& hook : g_hooks) hook = {};
}

void SetNotice(float notice) {
    g_notice.store(std::isfinite(notice) ? Clamp(notice, 0.1f, 1.0f) : 1.0f,
                   std::memory_order_relaxed);
}

namespace {
std::atomic<bool> g_crouchFirm{false};
std::atomic<float> g_hips{NAN};
}  // namespace

void PublishCrouch(bool crouched, bool firm, float hips) {
    g_crouched.store(crouched, std::memory_order_relaxed);
    g_crouchFirm.store(firm, std::memory_order_relaxed);
    g_hips.store(hips, std::memory_order_relaxed);
    g_crouchMs.store(GetTickCount64(), std::memory_order_relaxed);
}

float HipsRead() {
    const uint64_t at = g_crouchMs.load(std::memory_order_relaxed);
    if (at == 0 || GetTickCount64() - at > kCrouchFreshMs) return NAN;
    return g_hips.load(std::memory_order_relaxed);
}

namespace {
std::atomic<bool> g_runCrouch{true};
}  // namespace

void SetRunCrouch(bool on) { g_runCrouch.store(on, std::memory_order_relaxed); }
bool RunCrouchOn() { return g_runCrouch.load(std::memory_order_relaxed); }

int CrouchRead() {
    const uint64_t at = g_crouchMs.load(std::memory_order_relaxed);
    if (at == 0 || GetTickCount64() - at > kCrouchFreshMs) return -1;
    if (!g_crouchFirm.load(std::memory_order_relaxed)) return -1;
    return g_crouched.load(std::memory_order_relaxed) ? 1 : 0;
}

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "sneaknotice"; }
    // The enemies' noticing while Jin is crouched (sneak.txt notice, docs/SNEAK.md).
    bool Install(const feature::InstallCtx& c) override {
        sneak::InstallNotice(c.base);
        return true;
    }
    void Remove() override {
        sneak::RemoveNotice();
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::sneak
