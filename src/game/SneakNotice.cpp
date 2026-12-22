#include "game/SneakNotice.h"

#include <mutex>
#include "core/PerfHook.h"  // perf/game-thread

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstring>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "feature/Feature.h"
#include "game/IntroHorde.h"
#include "game/Sneak.h"
#include "game/Sumigakure.h"
#include "game/ThreatCues.h"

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
constexpr uintptr_t kRecordMeter = 0xA8;     // the meter, 0 to 1 (docs/RE-NOTES.md)
constexpr uintptr_t kAwarenessOwner = 0x08;  // rdi (the awareness object) + 8: the onlooker
constexpr uintptr_t kGameDt = 0x149EDF8;     // the game's dt, the one the mulss multiplies by
constexpr uintptr_t kFeet = 0x180;           // a person's feet in the world, cm (IntroHorde.h)

uintptr_t g_base = 0;
SafetyHookMid g_hooks[kSiteCount];
std::atomic<float> g_notice{0.3f};       // crouched
std::atomic<float> g_noticeStand{0.5f};  // standing or walking
std::atomic<float> g_noticeRun{0.8f};    // at a run
std::atomic<float> g_speed{NAN};         // his own speed (cm/s), with the crouch read
std::atomic<bool> g_crouched{false};
std::atomic<uint64_t> g_crouchMs{0};
std::atomic<uint64_t> g_scaled{0};
std::atomic<uint64_t> g_lastLog{0};
std::atomic<uint64_t> g_forceUntil{0};
std::atomic<uint64_t> g_forced{0};
// SuppressNoticeUntil (Sumigakure's ink).
std::atomic<uint64_t> g_suppressUntil{0};
std::atomic<float> g_suppressScale{1.0f};
std::atomic<float> g_suppressNear{0.0f};
std::atomic<uint32_t> g_suppressed{0};
// The rebuild's words (Sneak.h NoticeScaleFor) and the posture of the last image.
std::atomic<float> g_noticeCreep{0.4f};
std::atomic<float> g_noticeSprint{1.0f};
std::atomic<float> g_noticeDuck{0.7f};
std::atomic<float> g_duckShare{0.4f};
std::atomic<float> g_noticeCover{0.5f};
std::atomic<bool> g_tellOn{true};
std::atomic<float> g_tellAt{0.25f};
std::atomic<bool> g_hidden{false};
std::atomic<bool> g_coverAssassinate{true};
std::atomic<float> g_behindReach{10.0f};
std::atomic<float> g_duck{NAN};
// The skill tree's words (Sneak.h Settings, 2026-12-16): the creep's top speed, a crouched run's
// share, and the grace (Kasumi) with its book of onlookers (a try-lock: a busy book is no grace).
std::atomic<float> g_creepSpeed{kCreepSpeed};
std::atomic<float> g_crouchRun{1.0f};
std::atomic<float> g_graceS{0.0f};
std::atomic<float> g_graceScale{0.5f};
std::atomic_flag g_graceBusy = ATOMIC_FLAG_INIT;
GraceBook g_graceBook;  // g_graceBusy
std::atomic<uint64_t> g_graced{0};
// The tell: meters for the samurai that passed tell_at, not yet taken by the pose.
std::atomic<int> g_tells{0};
std::atomic<uintptr_t> g_tellWho{0};
std::atomic<float> g_tellMeter{0.0f};

bool Matches(uintptr_t offset, const uint8_t* bytes, size_t size) {
    return std::memcmp(reinterpret_cast<const void*>(g_base + offset), bytes, size) == 0;
}

// A read that a bad pointer cannot crash (the log's detail only).
bool SafeRead(uintptr_t at, void* out, size_t size) {
    if (at < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(at), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

std::atomic<uint64_t> g_lastEventLog{0};
std::atomic<uint64_t> g_spotted{0};
// The relief director's heat (ReinforceGame.cpp, Heat.h; docs/MACRO-LOOP.md 3.1): every crossing of
// half or full for the samurai, taken (and zeroed) by TakeNoticed; the last fill for the samurai;
// the calls that force the game's spotting (the horn, the challenge), taken by TakeCalls.
std::atomic<int> g_halvesOut{0};
std::atomic<int> g_spottedOut{0};
std::atomic<uint64_t> g_lastFillMs{0};
std::atomic<int> g_callsOut{0};

// The detection log (2026-12-11, "who saw Jin, how far, crouched or not"): the meter of an
// onlooker for Jin crossing half (noticing) or full (spotted) on this fill. At most one line a
// tenth of a second.
void LogCross(const safetyhook::Context& ctx, uintptr_t jin, float meter, float add, float rate,
              float game, bool crouched, float speed, float scale) {
    const bool full = Crosses(meter, add, 1.0f);
    if (!full && !Crosses(meter, add, 0.5f)) return;
    const uint64_t now = GetTickCount64();
    uint64_t last = g_lastEventLog.load(std::memory_order_relaxed);
    if (full) g_spotted.fetch_add(1, std::memory_order_relaxed);
    (full ? g_spottedOut : g_halvesOut).fetch_add(1, std::memory_order_relaxed);  // the heat's (TakeNoticed)
    if (now - last < 100 || !g_lastEventLog.compare_exchange_strong(last, now)) return;
    uintptr_t who = 0;
    float at[3] = {NAN, NAN, NAN}, jinAt[3] = {NAN, NAN, NAN};
    SafeRead(ctx.rdi + kAwarenessOwner, &who, sizeof(who));
    SafeRead(who + kFeet, at, sizeof(at));
    SafeRead(jin + kFeet, jinAt, sizeof(jinAt));
    const float dx = at[0] - jinAt[0], dy = at[1] - jinAt[1], dz = at[2] - jinAt[2];
    const float m = std::sqrt(dx * dx + dy * dy + dz * dz) / 100.0f;
    Log("sneak: %s by %llX at %.1f m (%s, %.0f cm/s): his meter %.2f -> %.2f, filling %.3f/s "
        "(the game's %.3f/s x%.2f); %llu spotted so far",
        full ? "SPOTTED" : "noticing (half)", static_cast<unsigned long long>(who),
        static_cast<double>(m), crouched ? "crouched" : speed >= kRunSpeed ? "running" : "standing",
        static_cast<double>(speed), static_cast<double>(meter),
        static_cast<double>(meter + add > 1.0f ? 1.0f : meter + add), static_cast<double>(rate),
        static_cast<double>(game), static_cast<double>(scale),
        static_cast<unsigned long long>(g_spotted.load(std::memory_order_relaxed)));
}

// How far the onlooker of this fill is from the samurai (cm), NAN when either is not read.
float OnlookerDistance(const safetyhook::Context& ctx, uintptr_t jin) {
    uintptr_t who = 0;
    float at[3] = {}, jinAt[3] = {};
    if (!SafeRead(ctx.rdi + kAwarenessOwner, &who, sizeof(who)) || !SafeRead(who + kFeet, at, sizeof(at)) ||
        !SafeRead(jin + kFeet, jinAt, sizeof(jinAt))) {
        return NAN;
    }
    const float dx = at[0] - jinAt[0], dy = at[1] - jinAt[1], dz = at[2] - jinAt[2];
    return std::sqrt(dx * dx + dy * dy + dz * dz);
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
            // The peripheral cues see this fill too (the challenge's call).
            float meter = NAN, dt = NAN;
            uintptr_t onlooker = 0;
            if (SafeRead(ctx.rbx + kRecordMeter, &meter, sizeof(meter)) &&
                SafeRead(g_base + kGameDt, &dt, sizeof(dt)) && std::isfinite(dt) && dt > 0.0f &&
                SafeRead(ctx.rdi + kAwarenessOwner, &onlooker, sizeof(onlooker))) {
                threatcues::NoteSeen(onlooker, meter + kForceRate * dt);
            }
            return;
        }
    }
    // Jin: the game's local hero (a global of the image, always readable).
    const uintptr_t jin = *reinterpret_cast<const volatile uintptr_t*>(g_base + horde::kLocalHero);
    if (jin == 0 || ctx.rbx < 0x10000) return;
    // The record was just read by the game (+0x98 to +0x9A): its target is readable.
    const uintptr_t target = *reinterpret_cast<const uintptr_t*>(ctx.rbx + kRecordTarget);
    if (target != jin) return;
    const float rate = ctx.xmm6.f32[0];
    if (!std::isfinite(rate) || !(rate > 0.0f)) return;  // a drain or nothing: the game's
    g_lastFillMs.store(now, std::memory_order_relaxed);  // the heat's cooling waits (FillingWithin)
    const bool crouched = CrouchFresh(g_crouched.load(std::memory_order_relaxed),
                                      g_crouchMs.load(std::memory_order_relaxed), now);
    const uint64_t at = g_crouchMs.load(std::memory_order_relaxed);
    const float speed = at != 0 && now - at <= kCrouchFreshMs
                            ? g_speed.load(std::memory_order_relaxed)
                            : NAN;
    Settings s;
    s.notice = g_notice.load(std::memory_order_relaxed);
    s.noticeStand = g_noticeStand.load(std::memory_order_relaxed);
    s.noticeRun = g_noticeRun.load(std::memory_order_relaxed);
    s.noticeCreep = g_noticeCreep.load(std::memory_order_relaxed);
    s.noticeSprint = g_noticeSprint.load(std::memory_order_relaxed);
    s.noticeDuck = g_noticeDuck.load(std::memory_order_relaxed);
    s.duckShare = g_duckShare.load(std::memory_order_relaxed);
    s.noticeCover = g_noticeCover.load(std::memory_order_relaxed);
    s.creepSpeed = g_creepSpeed.load(std::memory_order_relaxed);
    s.crouchRun = g_crouchRun.load(std::memory_order_relaxed);
    const bool fresh = at != 0 && now - at <= kCrouchFreshMs;
    Posture posture;
    posture.crouched = crouched;
    posture.speed = speed;
    posture.cover = fresh && g_hidden.load(std::memory_order_relaxed);
    posture.duck = fresh ? g_duck.load(std::memory_order_relaxed) : NAN;
    const NoticeWhy why = NoticeScaleFor(s, posture);
    float scale = why.scale;
    // The grace (the skill tree's Kasumi): his first moment of noticing fills slower.
    const float graceS = g_graceS.load(std::memory_order_relaxed);
    if (graceS > 0.0f && !g_graceBusy.test_and_set(std::memory_order_acquire)) {
        uintptr_t onlooker = 0;
        float grace = 1.0f;
        if (SafeRead(ctx.rdi + kAwarenessOwner, &onlooker, sizeof(onlooker)) && onlooker) {
            grace = GraceScale(now, g_graceBook.FirstSeen(onlooker, now), graceS,
                               g_graceScale.load(std::memory_order_relaxed));
        }
        g_graceBusy.clear(std::memory_order_release);
        if (grace < 1.0f) {
            scale = Clamp(scale * grace, kLeastScale, 1.0f);
            g_graced.fetch_add(1, std::memory_order_relaxed);
        }
    }
    // Sumigakure's ink (SuppressNoticeUntil): past its near reach, at most the ink's share.
    const bool ink = now < g_suppressUntil.load(std::memory_order_relaxed);
    if (ink) {
        const float was = scale;
        scale = sumigakure::NoticeIn(scale, g_suppressScale.load(std::memory_order_relaxed), OnlookerDistance(ctx, jin),
                                     g_suppressNear.load(std::memory_order_relaxed));
        if (scale < was) g_suppressed.fetch_add(1, std::memory_order_relaxed);
    }
    const float scaled = rate * scale;
    ctx.xmm6.f32[0] = scaled;
    float meter = NAN, dt = NAN;
    if (SafeRead(ctx.rbx + kRecordMeter, &meter, sizeof(meter)) &&
        SafeRead(g_base + kGameDt, &dt, sizeof(dt)) && std::isfinite(dt) && dt > 0.0f) {
        LogCross(ctx, jin, meter, scaled * dt, scaled, rate, crouched, speed, scale);
        // The peripheral cues' seen glow (xr/PeripheralCues.h): who, and his meter after the fill.
        {
            uintptr_t who = 0;
            if (SafeRead(ctx.rdi + kAwarenessOwner, &who, sizeof(who))) {
                threatcues::NoteSeen(who, meter + scaled * dt);
            }
        }
        // The tell (Sneak.h TellNow): the pose takes it and decides (a fight, the gap).
        if (g_tellOn.load(std::memory_order_relaxed) &&
            Crosses(meter, scaled * dt, g_tellAt.load(std::memory_order_relaxed))) {
            uintptr_t who = 0;
            SafeRead(ctx.rdi + kAwarenessOwner, &who, sizeof(who));
            g_tellWho.store(who, std::memory_order_relaxed);
            g_tellMeter.store(meter + scaled * dt, std::memory_order_relaxed);
            g_tells.fetch_add(1, std::memory_order_release);
        }
    }
    const uint64_t count = g_scaled.fetch_add(1, std::memory_order_relaxed) + 1;
    uint64_t last = g_lastLog.load(std::memory_order_relaxed);
    if (now - last >= 5000 && g_lastLog.compare_exchange_strong(last, now)) {
        Log("sneak: noticing x%.2f (%s, %s, %.0f cm/s; the posture and gait x%.2f%s%s%s): an "
            "enemy's awareness of the samurai fills at %.3f/s, not %.3f/s (%llu scaled so far, %llu in a "
            "first moment's grace)",
            static_cast<double>(scale), crouched ? "crouched" : "standing", GaitName(why.gait),
            static_cast<double>(speed), static_cast<double>(why.base),
            why.duck ? ", the player ducked low" : "", why.cover ? ", the game's hidden stance" : "",
            ink ? ", Sumigakure's ink" : "",
            static_cast<double>(scaled), static_cast<double>(rate),
            static_cast<unsigned long long>(count),
            static_cast<unsigned long long>(g_graced.load(std::memory_order_relaxed)));
    }
}

}  // namespace

void InstallNotice(uintptr_t base) {
    g_base = base;
    int made = 0;
    for (size_t i = 0; i < kSiteCount; ++i) {
        if (Matches(kSites[i].checkAt, kSites[i].check, sizeof(kSites[i].check))) {
            g_hooks[i] =
                safetyhook::create_mid(reinterpret_cast<void*>(base + kSites[i].at), TSV_PERF_MID(OnRate, "SneakNotice: OnRate"));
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
    g_callsOut.fetch_add(1, std::memory_order_relaxed);  // the heat's horn (TakeCalls)
    const uint64_t before = g_forced.exchange(0, std::memory_order_relaxed);
    g_forceUntil.store(untilMs, std::memory_order_relaxed);
    Log("sneak: the challenge's call: enemies watching Jin spot him at %.1f/s for %.1f s "
        "(%llu meters filled fast by the last call)",
        static_cast<double>(kForceRate), static_cast<double>(untilMs - GetTickCount64()) / 1000.0,
        static_cast<unsigned long long>(before));
}

void EndForcedNotice() { g_forceUntil.store(0, std::memory_order_relaxed); }

uint32_t SuppressNoticeUntil(uint64_t untilMs, float scale, float nearCm) {
    g_suppressScale.store(scale, std::memory_order_relaxed);
    g_suppressNear.store(nearCm, std::memory_order_relaxed);
    g_suppressUntil.store(untilMs, std::memory_order_relaxed);
    const uint32_t slowed = g_suppressed.exchange(0, std::memory_order_relaxed);
    if (untilMs && NoticeHooks() == 0) Log("sneak: the ink slows nobody's noticing: the notice hooks are not in");
    return slowed;
}

int NoticeHooks() {
    int made = 0;
    for (const auto& hook : g_hooks) made += hook ? 1 : 0;
    return made;
}

void RemoveNotice() {
    for (auto& hook : g_hooks) hook = {};
}

void SetNotice(float crouched, float standing, float running) {
    const auto clean = [](float n) { return std::isfinite(n) ? Clamp(n, 0.1f, 1.0f) : 1.0f; };
    g_notice.store(clean(crouched), std::memory_order_relaxed);
    g_noticeStand.store(clean(standing), std::memory_order_relaxed);
    g_noticeRun.store(clean(running), std::memory_order_relaxed);
}

void SetSneak(const Settings& s) {
    const auto clean = [](float n) { return std::isfinite(n) ? Clamp(n, 0.1f, 1.0f) : 1.0f; };
    g_noticeCreep.store(clean(s.noticeCreep), std::memory_order_relaxed);
    g_noticeSprint.store(clean(s.noticeSprint), std::memory_order_relaxed);
    g_noticeDuck.store(clean(s.noticeDuck), std::memory_order_relaxed);
    g_duckShare.store(std::isfinite(s.duckShare) ? Clamp(s.duckShare, 0.2f, 0.8f) : 0.4f,
                      std::memory_order_relaxed);
    g_noticeCover.store(clean(s.noticeCover), std::memory_order_relaxed);
    g_tellOn.store(s.tell, std::memory_order_relaxed);
    g_tellAt.store(std::isfinite(s.tellAt) ? Clamp(s.tellAt, 0.05f, 0.9f) : 0.25f,
                   std::memory_order_relaxed);
    g_coverAssassinate.store(s.coverAssassinate, std::memory_order_relaxed);
    g_behindReach.store(std::isfinite(s.behindReach) ? Clamp(s.behindReach, 0.0f, 30.0f) : 0.0f,
                        std::memory_order_relaxed);
    g_creepSpeed.store(std::isfinite(s.creepSpeed) ? Clamp(s.creepSpeed, 100.0f, 250.0f) : kCreepSpeed,
                       std::memory_order_relaxed);
    g_crouchRun.store(std::isfinite(s.crouchRun) ? Clamp(s.crouchRun, 0.5f, 1.0f) : 1.0f, std::memory_order_relaxed);
    g_graceS.store(std::isfinite(s.graceS) ? Clamp(s.graceS, 0.0f, 3.0f) : 0.0f, std::memory_order_relaxed);
    g_graceScale.store(std::isfinite(s.graceScale) ? Clamp(s.graceScale, 0.1f, 1.0f) : 0.5f,
                       std::memory_order_relaxed);
}

bool CoverAssassinate() { return g_coverAssassinate.load(std::memory_order_relaxed); }
float BehindReach() { return g_behindReach.load(std::memory_order_relaxed); }

void PublishPosture(bool hidden, float duck) {
    g_hidden.store(hidden, std::memory_order_relaxed);
    g_duck.store(duck, std::memory_order_relaxed);
}

bool HiddenRead() {
    const uint64_t at = g_crouchMs.load(std::memory_order_relaxed);
    return at != 0 && GetTickCount64() - at <= kCrouchFreshMs &&
           g_hidden.load(std::memory_order_relaxed);
}

int TakeTell(uintptr_t* who, float* meter) {
    const int n = g_tells.exchange(0, std::memory_order_acquire);
    if (who) *who = g_tellWho.load(std::memory_order_relaxed);
    if (meter) *meter = g_tellMeter.load(std::memory_order_relaxed);
    return n;
}

namespace {
std::atomic<bool> g_crouchFirm{false};
std::atomic<float> g_hips{NAN};
}  // namespace

void PublishCrouch(bool crouched, bool firm, float hips, float speed) {
    g_crouched.store(crouched, std::memory_order_relaxed);
    g_speed.store(speed, std::memory_order_relaxed);
    g_crouchFirm.store(firm, std::memory_order_relaxed);
    g_hips.store(hips, std::memory_order_relaxed);
    g_crouchMs.store(GetTickCount64(), std::memory_order_relaxed);
}

void TakeNoticed(int* halves, int* spotted) {
    const int h = g_halvesOut.exchange(0, std::memory_order_relaxed);
    const int f = g_spottedOut.exchange(0, std::memory_order_relaxed);
    if (halves) *halves = h;
    if (spotted) *spotted = f;
}

int TakeCalls() { return g_callsOut.exchange(0, std::memory_order_relaxed); }

bool FillingWithin(uint64_t ms) {
    const uint64_t at = g_lastFillMs.load(std::memory_order_relaxed);
    return at != 0 && GetTickCount64() - at <= ms;
}

float SpeedRead() {
    const uint64_t at = g_crouchMs.load(std::memory_order_relaxed);
    if (at == 0 || GetTickCount64() - at > kCrouchFreshMs) return NAN;
    return g_speed.load(std::memory_order_relaxed);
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

namespace {
std::atomic<int> g_taps{0};
std::atomic<int> g_press{0};
}  // namespace

namespace {
std::mutex g_snapLock;
crouch::Decision::Snap g_snap;  // g_snapLock
uint64_t g_snapMs = 0;          // g_snapLock
std::atomic<int> g_fastTo{-1};
}  // namespace

void PublishDecision(const crouch::Decision::Snap& snap) {
    std::lock_guard lock(g_snapLock);
    g_snap = snap;
    g_snapMs = GetTickCount64();
}

bool LatestDecision(crouch::Decision::Snap* out, uint64_t* ageMs) {
    std::lock_guard lock(g_snapLock);
    if (g_snapMs == 0) return false;
    *out = g_snap;
    *ageMs = GetTickCount64() - g_snapMs;
    return true;
}

void PostFastTap(int to) { g_fastTo.store(to, std::memory_order_release); }
int TakeFastTap() { return g_fastTo.exchange(-1, std::memory_order_acq_rel); }
bool FastPending() { return g_fastTo.load(std::memory_order_acquire) >= 0; }

void PostTap() { g_taps.fetch_add(1, std::memory_order_relaxed); }
int TakeTaps() { return g_taps.exchange(0, std::memory_order_relaxed); }
void RequestPress(int act) { g_press.store(act, std::memory_order_relaxed); }
int TakePress() { return g_press.exchange(0, std::memory_order_relaxed); }

bool DecisionFresh() {
    const uint64_t at = g_crouchMs.load(std::memory_order_relaxed);
    return at != 0 && GetTickCount64() - at <= kCrouchFreshMs;
}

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
