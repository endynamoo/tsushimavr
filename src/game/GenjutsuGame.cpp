#include "game/GenjutsuGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "game/CutsceneSkipGame.h"
#include "game/GameMove.h"
#include "game/IntroHorde.h"
#include "game/JinBuffsGame.h"
#include "game/JinDown.h"
#include "game/JutsuArts.h"
#include "game/JutsuGame.h"
#include "game/KageKubiGame.h"
#include "game/KiGame.h"
#include "game/MushinStormGame.h"
#include "game/PlaceJinGame.h"
#include "game/RealHit.h"
#include "game/SmokeAtPoint.h"
#include "game/SmokeAtPointGame.h"
#include "game/SteadyRender.h"
#include "xr/DebugPanelLayer.h"
#include "xr/HeadTracking.h"

namespace tsv::genjutsu {
namespace {

constexpr uintptr_t kHealth = 0x1974;  // RealHit.cpp kHealth
constexpr uintptr_t kMost = 0x1970;    // his most health
constexpr uintptr_t kPlace = 0x180;    // a person's feet, the world (cm)
constexpr uintptr_t kMatrix = 0x150;   // his world matrix (rows; the x axis his front)
constexpr uint64_t kBannerMs = 2500;

std::mutex g_lock;  // g_ill
Illusion g_ill;
std::atomic<bool> g_armed{false};          // g_ill.armed(), for the damage step's quick look
std::atomic<uint64_t> g_graceUntil{0};     // lethal hits spared until then
std::atomic<uintptr_t> g_armJin{0};        // the Jin it was armed on (a load makes a new one)
std::atomic<uintptr_t> g_lastAttacker{0};  // NoteAttacker
std::atomic<uint64_t> g_lastAttackerAt{0};
std::atomic<bool> g_payAsk{false};
std::atomic<float> g_payResolve{0.0f};
std::atomic<float> g_power{1.0f};  // the armed cast's (Jutsu.h PowerOf): over 1, a heal at the swap

// The trigger, from the damage step to the camera update.
std::atomic<uint64_t> g_trigAt{0};
std::atomic<uintptr_t> g_trigKiller{0};
std::atomic<uint64_t> g_trigKillerAt{0};
std::atomic<uint32_t> g_graceHits{0};

// The black sky (GenjutsuSky.h): the illusion's triggers and its hard ends (a cutscene, a menu,
// a load, a death) so far, read by the blend.
std::atomic<uint32_t> g_triggers{0};
std::atomic<uint32_t> g_cuts{0};
std::mutex g_skyLock;  // g_sky
Sky g_sky;
bool g_skyKnown = false;
std::atomic<uint32_t> g_skyVersion{0};

// The blend's own (the game's thread).
uint32_t g_skySeenVersion = 0;
Sky g_skyNow;
BlackSky g_blackSky;
int g_skyNames = 0;  // 0 not checked, 1 all match the exe's table, -1 a mismatch (no writes)
bool g_skyStormSaid = false;
bool g_skyWriting = false;

// The camera update's own.
uintptr_t g_strikeTarget = 0;
uint64_t g_swappedAt = 0;
// The swap's new facing for the view (TakeSwapFacing): the tick it was set (0: none) and radians.
std::atomic<uint64_t> g_swapFacingTick{0};
std::atomic<float> g_swapFacing{0.0f};

template <typename T>
bool ReadValue(uintptr_t address, T* out) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), sizeof(T));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

uintptr_t JinNow() {
    const uintptr_t base = jutsu::Base();
    uintptr_t jin = 0;
    return base && ReadValue(base + horde::kLocalHero, &jin) && jin >= 0x10000 ? jin : 0;
}

// The way a person faces, degrees about +Z (his world matrix's x axis); NAN if not read.
float YawOf(uintptr_t person) {
    float m[16] = {};
    if (!ReadValue(person + kMatrix, &m) || !std::isfinite(m[0]) || !std::isfinite(m[1]) ||
        (std::fabs(m[0]) < 1e-6f && std::fabs(m[1]) < 1e-6f)) {
        return NAN;
    }
    return std::atan2(m[1], m[0]) * 180.0f / kPi;
}

// The damage step's join (the game's thread, JinBuffsGame.cpp OnDamage): Jin's health damage, and
// what it is to be.
float Guard(uintptr_t jin, float damage) {
    const uint64_t now = GetTickCount64();
    if (!g_armed.load(std::memory_order_relaxed) &&
        now >= g_graceUntil.load(std::memory_order_relaxed)) {
        return damage;
    }
    float health = 0.0f, most = 0.0f;
    int32_t life = 0;
    if (!ReadValue(jin + kHealth, &health) || !ReadValue(jin + kMost, &most)) return damage;
    // Down already (JinDown.h): the killing hit came before; every later one is the game's.
    const bool lifeRead = ReadValue(jin + gamemove::kLifeState, &life);
    if (!jindown::LethalGuardMay(lifeRead, life)) return damage;
    if (!Lethal(health, damage)) return damage;
    Verdict v = Verdict::Pass;
    {
        std::lock_guard lock(g_lock);
        v = g_ill.OnLethal(now);
        if (v == Verdict::Trigger) g_triggers.fetch_add(1, std::memory_order_relaxed);
        g_armed.store(g_ill.armed(), std::memory_order_relaxed);
    }
    if (v == Verdict::Pass) return damage;
    const float spared = SpareDamage(health, most, damage);
    if (v == Verdict::Trigger) {
        g_graceUntil.store(now + kGraceMs, std::memory_order_relaxed);
        g_trigKiller.store(g_lastAttacker.load(std::memory_order_relaxed), std::memory_order_relaxed);
        g_trigKillerAt.store(g_lastAttackerAt.load(std::memory_order_relaxed), std::memory_order_relaxed);
        g_trigAt.store(now, std::memory_order_release);
        Log("%s: TRIGGER: a hit of %.1f would have killed Jin (%.1f of %.1f health): %.1f instead, "
            "he keeps %.1f; the last attacker %llX (%.2f s ago); every lethal hit is spared for "
            "%.1f s",
            kName, damage, health, most, spared, health - spared,
            static_cast<unsigned long long>(g_lastAttacker.load(std::memory_order_relaxed)),
            g_lastAttackerAt.load(std::memory_order_relaxed)
                ? (now - g_lastAttackerAt.load(std::memory_order_relaxed)) / 1000.0
                : -1.0,
            kGraceMs / 1000.0);
    } else {
        const uint32_t n = g_graceHits.fetch_add(1, std::memory_order_relaxed) + 1;
        if (n <= 8) {
            Log("%s: grace: another lethal hit of %.1f on Jin (%.1f health) spared: %.1f instead",
                kName, damage, health, spared);
        }
    }
    return spared;
}

// An empowered cast's heal (Genjutsu.h HealTo), the camera update at the swap: Jin up to
// kKeepShare x the power of his most health.
void Heal(uintptr_t jin) {
    const float power = g_power.exchange(1.0f, std::memory_order_relaxed);
    if (!(power > 1.0f) || !jin) return;
    float health = 0.0f, most = 0.0f;
    if (!ReadValue(jin + kHealth, &health) || !ReadValue(jin + kMost, &most)) return;
    const float to = HealTo(health, most, kKeepShare * power);
    bool wrote = false;
    if (to > health) {
        __try {
            *reinterpret_cast<volatile float*>(jin + kHealth) = to;
            wrote = true;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            wrote = false;
        }
    }
    Log("%s: EMPOWERED (two hands, x%.1f): Jin healed %.1f -> %.1f of %.1f%s", kName, power, health,
        wrote ? to : health, most, to > health ? (wrote ? "" : " (the write FAILED)") : " (he had that much)");
}

// The smoke (the game's own smoke bomb, set off at once: SmokeAtPoint.h) at `place`.
bool Smoke(const float place[3], const char* where) {
    bool fused = false;
    if (!smokeatpoint::Ready(&fused) || !fused) return false;
    return smokeatpoint::Spawn(smokeatpoint::kAmmoSmoke, place, smokeatpoint::kLiftDefault, 0.0f,
                               where) != 0;
}

// The camera update, at a trigger: the killer judged, the smoke, the slowdown, the banner, and
// the swap (or the blink away).
void RunSwap(uintptr_t jin, uint64_t trigAt, uint64_t now) {
    const uintptr_t killer = g_trigKiller.load(std::memory_order_relaxed);
    float me[3] = {}, him[3] = {};
    const bool jinPlaced = jin && ReadValue(jin + kPlace, &me);
    const bool himPlaced = killer && ReadValue(killer + kPlace, &him);
    KillerIn in;
    in.who = killer;
    in.seenAt = g_trigKillerAt.load(std::memory_order_relaxed);
    in.now = trigAt;
    in.placed = jinPlaced && himPlaced;
    in.apartCm = in.placed ? std::sqrt((me[0] - him[0]) * (me[0] - him[0]) +
                                       (me[1] - him[1]) * (me[1] - him[1]))
                           : NAN;
    float hisHealth = 0.0f;
    int32_t hisLife = -1;
    in.alive = killer && ReadValue(killer + kHealth, &hisHealth) && hisHealth > 0.0f &&
               ReadValue(killer + gamemove::kLifeState, &hisLife) && hisLife == 0;
    in.ally = killer && realhit::IsAlly(killer);
    const Killer k = Judge(in);
    xr::CuePulse(1.0f, 300);
    xr::debugpanellayer::ShowBanner("Genjutsu", kBannerMs, ki::kYawDeg, ki::kPitchDeg);
    const bool slowed = kagekubi::StartSlow(kName);
    if (!jinPlaced) {
        Log("%s: Jin survives, but his place is not read: no smoke, no swap (%s)", kName,
            KillerName(k));
        return;
    }
    const bool smokeJin = Smoke(me, "genjutsu at Jin's spot");
    if (k == Killer::Swap) {
        const bool smokeHim = Smoke(him, "genjutsu at the killer's spot");
        Swap sw;
        if (!PlanSwap(me, him, YawOf(killer), &sw)) {
            Log("%s: the swap could not be planned (a place is not finite): Jin survives only", kName);
            return;
        }
        // He first (Jin's body left out of the ground ray at Jin's spot), then Jin behind him.
        char saidHim[160] = "", saidJin[160] = "";
        const bool movedHim = placejin::PlaceNow(killer, sw.foeTo, sw.foeYaw, saidHim, sizeof(saidHim));
        const bool movedJin = placejin::PlaceNow(jin, sw.jinTo, sw.jinYaw, saidJin, sizeof(saidJin));
        g_strikeTarget = killer;
        g_swappedAt = now;
        if (movedJin && std::isfinite(sw.jinYaw)) {
            g_swapFacing.store(sw.jinYaw * kPi / 180.0f, std::memory_order_relaxed);
            g_swapFacingTick.store(GetTickCount64(), std::memory_order_release);
        }
        Log("%s: THE SWAP with %llX (%.1f m apart): he %s; Jin %s; the smoke %s at Jin's spot, %s "
            "at his; the world %s; the stab in %.2f s",
            kName, static_cast<unsigned long long>(killer), in.apartCm / 100.0f,
            movedHim ? saidHim : "NOT moved", movedJin ? saidJin : "NOT moved",
            smokeJin ? "made" : "NOT made", smokeHim ? "made" : "NOT made",
            slowed ? "slowed (Kage-Kubi's)" : "not slowed (kage_kubi.txt slows nothing)",
            kStrikeAfterMs / 1000.0);
        return;
    }
    // No killer to swap with: the blink away.
    float to[3] = {}, yaw = 0.0f;
    const bool planned = PlanBlink(me, himPlaced ? him : nullptr, YawOf(jin), to, &yaw);
    char said[160] = "";
    const bool moved = planned && placejin::PlaceNow(jin, to, yaw, said, sizeof(said));
    Log("%s: no swap (%s; attacker %llX, %.1f m): Jin survives and blinks %.0f m %s: %s; the smoke "
        "%s",
        kName, KillerName(k), static_cast<unsigned long long>(killer),
        std::isfinite(in.apartCm) ? in.apartCm / 100.0f : -1.0f, kBlinkCm / 100.0f,
        himPlaced ? "away from him" : "back", moved ? said : "NOT moved",
        smokeJin ? "made at his spot" : "NOT made");
}

// Every name of the black sky's look against the exe's table (SteadyRender.h kNamesTable).
bool SkyNamesMatch() {
    __try {
        const auto* table = reinterpret_cast<const char* const*>(
            reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)) + steady::kNamesTable);
        for (const SkyLook& l : kSkyLook) {
            const char* got = table[l.id];
            if (!got || std::strcmp(got, l.name) != 0) {
                Log("%s: sky: parameter %d is not %s in this exe: the black sky stays away", kName,
                    l.id, l.name);
                return false;
            }
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("%s: sky: the exe's name table could not be read: the black sky stays away", kName);
        return false;
    }
}

// The cancel at a hard end: the black sky goes at once (no ease).
bool CancelCut(const char* why) {
    const bool was = Cancel(why);
    if (was) g_cuts.fetch_add(1, std::memory_order_relaxed);
    return was;
}

}  // namespace

bool Arm(bool spend, float resolve, float power) {
    if (realhit::JinIsDead() || realhit::JinIsDowned()) {
        Log("%s: NOT armed: Jin is down", kName);
        jutsu::Say(jutsu::Spell::Genjutsu, jutsu::WhyFor("down"));
        return false;
    }
    if (!jinbuffs::SetLethalGuard(&Guard)) {
        Log("%s: NOT armed: the game's damage step could not be hooked (safe mode, or its code not "
            "found): a killing hit could not be spared",
            kName);
        jutsu::Say(jutsu::Spell::Genjutsu, "the illusion cannot be cast (safe mode)");
        return false;
    }
    const uint64_t now = GetTickCount64();
    {
        std::lock_guard lock(g_lock);
        g_ill.Arm(now);
        g_armed.store(true, std::memory_order_relaxed);
    }
    g_armJin.store(JinNow(), std::memory_order_relaxed);
    g_payResolve.store(resolve, std::memory_order_relaxed);
    g_payAsk.store(spend, std::memory_order_relaxed);
    g_power.store(power, std::memory_order_relaxed);
    xr::CuePulse(0.5f, 150);
    xr::debugpanellayer::ShowBanner("Genjutsu: the illusion is cast", 2000, ki::kYawDeg, ki::kPitchDeg);
    Log("%s: ARMED%s: the next hit that would kill Jin is spared, and he and his killer swap places "
        "(the sign again ends it)%s",
        kName, power > 1.0f ? " EMPOWERED (two hands)" : "",
        power > 1.0f ? "; at the swap Jin is also healed to half his health" : "");
    return true;
}

bool Armed() { return g_armed.load(std::memory_order_relaxed); }

bool Cancel(const char* why) {
    bool was = false;
    {
        std::lock_guard lock(g_lock);
        was = g_ill.Cancel();
        g_armed.store(false, std::memory_order_relaxed);
    }
    if (was) {
        xr::debugpanellayer::ShowBanner("Genjutsu: off", 2000, ki::kYawDeg, ki::kPitchDeg);
        Log("%s: ended without a trigger (%s)", kName, why ? why : "?");
    }
    return was;
}

void NoteAttacker(uintptr_t attacker) {
    if (!attacker) return;
    g_lastAttacker.store(attacker, std::memory_order_relaxed);
    g_lastAttackerAt.store(GetTickCount64(), std::memory_order_relaxed);
}

void GameStep(uintptr_t jin, bool dead, uint64_t now) {
    if (g_payAsk.exchange(false, std::memory_order_relaxed)) {
        const float resolve = g_payResolve.load(std::memory_order_relaxed);
        float before = 0.0f;
        const uintptr_t base = jutsu::Base();
        const bool known = ki::Read(base, &before);
        const bool spent = ki::Pay(base, ki::Ability::Genjutsu, resolve);
        Log("%s: the cost: %.1f %s%s (%.2f before)", kName, resolve, ki::Unit(),
            spent ? " spent" : " NOT spent (the spend failed)", known ? before : -1.0f);
    }
    if (g_armed.load(std::memory_order_relaxed)) {
        const uintptr_t armedOn = g_armJin.load(std::memory_order_relaxed);
        if (clockslot::CutsceneNow(now) || clockslot::MenuNow(now)) {
            CancelCut("a cutscene or a menu");
        } else if (jin && armedOn && jin != armedOn) {
            CancelCut("a load: a new Jin");
        } else if (dead) {
            CancelCut("Jin went down another way (the damage step never saw the killing hit)");
        }
    }
    if (const uint64_t at = g_trigAt.exchange(0, std::memory_order_acquire)) {
        g_graceHits.store(0, std::memory_order_relaxed);
        if (now > at && now - at > kTriggerFreshMs) {
            Log("%s: the trigger went stale (%.1f s; the camera update did not run): Jin survived, "
                "no swap",
                kName, (now - at) / 1000.0);
        } else {
            RunSwap(jin, at, now);
            Heal(jin);
        }
    }
    if (g_strikeTarget && StrikeDue(g_swappedAt, now)) {
        realhit::GenjutsuStrike(g_strikeTarget);
        g_strikeTarget = 0;
        g_swappedAt = 0;
    }
}

void SetSky(const Sky& sky) {
    {
        std::lock_guard lock(g_skyLock);
        if (g_skyKnown && SameSky(sky, g_sky)) return;
        g_skyKnown = true;
        g_sky = sky;
    }
    g_skyVersion.fetch_add(1, std::memory_order_release);
    if (!sky.black) {
        Log("%s: sky: none (jutsu.txt \"genjutsu sky none\"): the cast leaves the sky alone", kName);
        return;
    }
    Log("%s: sky: black at the cast (strength %.2f; in %.2f s, back %.2f s when the sign ends it, "
        "%.2f s at the trigger%s; over Mushin's storm while both)",
        kName, sky.strength, sky.easeMs / 1000.0, sky.backMs / 1000.0, sky.breakMs / 1000.0,
        sky.flash ? " with a flash" : ", no flash");
}

void OnBlend(uint8_t* set, bool cutscene) {
    const uint32_t version = g_skyVersion.load(std::memory_order_acquire);
    if (version != g_skySeenVersion) {
        std::lock_guard lock(g_skyLock);
        g_skyNow = g_sky;
        g_skySeenVersion = version;
    }
    if (!set) return;
    SkyIn in;
    in.triggers = g_triggers.load(std::memory_order_relaxed);
    in.cuts = g_cuts.load(std::memory_order_relaxed);
    in.armed = g_armed.load(std::memory_order_relaxed);
    in.hardCut = cutscene;
    in.now = GetTickCount64();
    SkyEvent ev = SkyEvent::None;
    const float w = g_blackSky.Step(in, g_skyNow, &ev) * g_skyNow.strength;
    const float flash = g_blackSky.Flash(in.now, g_skyNow);
    const bool storm = mushin::StormWrites();
    switch (ev) {
        case SkyEvent::None: break;
        case SkyEvent::Falling:
            Log("%s: sky: the illusion is cast: falling to black over %.2f s (strength %.2f)%s", kName,
                g_skyNow.easeMs / 1000.0, g_skyNow.strength, storm ? "; over Mushin's storm" : "");
            break;
        case SkyEvent::Black:
            Log("%s: sky: black (held while the illusion is armed)", kName);
            break;
        case SkyEvent::Breaking:
            Log("%s: sky: the illusion breaks (the trigger): the sky back in %.2f s%s", kName,
                g_skyNow.breakMs / 1000.0, g_skyNow.flash ? " with a flash" : "");
            break;
        case SkyEvent::Lifting:
            Log("%s: sky: the illusion ended by the sign: lifting over %.2f s", kName,
                g_skyNow.backMs / 1000.0);
            break;
        case SkyEvent::Cut:
            Log("%s: sky: cut to the game's own at once (%s)", kName,
                cutscene ? "a cutscene" : !g_skyNow.black ? "the setting" : "a menu, a load or a death");
            break;
        case SkyEvent::Clear:
            Log("%s: sky: the game's own sky again", kName);
            break;
    }
    if (!(w > 0.0f) && !(flash > 0.0f)) {
        g_skyWriting = false;
        g_skyStormSaid = false;
        return;
    }
    if (g_skyNames == 0) g_skyNames = SkyNamesMatch() ? 1 : -1;
    if (g_skyNames < 0 || !steady::LooksLikeSet(set)) return;
    const int wrote = ApplySky(set, w, flash);
    if (!g_skyWriting) {
        g_skyWriting = true;
        Log("%s: sky: writing %d of %d parameters of the blended set", kName, wrote, kSkyLookCount);
    }
    if (storm && !g_skyStormSaid) {
        g_skyStormSaid = true;
        Log("%s: sky: Mushin's storm writes too: the black sky is written over it (it wins while both)",
            kName);
    }
}

void Struck(uintptr_t target, bool landed, const char* how) {
    if (landed) xr::CuePulse(0.9f, 200);
    Log("%s: the stab in his back on %llX: %s (%s); the fight goes on", kName,
        static_cast<unsigned long long>(target), landed ? "LANDED" : "did not land", how ? how : "?");
}

bool TakeSwapFacing(float* radians) {
    if (g_swapFacingTick.load(std::memory_order_relaxed) == 0) return false;
    const uint64_t tick = g_swapFacingTick.exchange(0, std::memory_order_acquire);
    if (tick == 0 || GetTickCount64() - tick > 1000) return false;
    *radians = g_swapFacing.load(std::memory_order_relaxed);
    return true;
}

}  // namespace tsv::genjutsu
