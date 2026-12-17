#include "game/jutsu/GofuGame.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "game/EnemyReactionGame.h"
#include "game/IntroHorde.h"
#include "game/JinBuffsGame.h"
#include "game/JutsuArts.h"
#include "game/JutsuGame.h"
#include "game/JutsuSound.h"
#include "game/KiGame.h"
#include "game/RealHit.h"
#include "game/ThreatCues.h"
#include "game/jutsu/ArtSwitch.h"
#include "render/Paper.h"
#include "xr/DebugPanelLayer.h"
#include "xr/HeadTracking.h"

namespace tsv::gofu {
namespace {

constexpr uintptr_t kMost = 0x1970;          // the onryō's most health, its health next (GenjutsuGame.cpp)
constexpr uintptr_t kHealth = 0x1974;
constexpr int kGuardOrder = -100;            // first in the lethal guards' chain: before Genjutsu
constexpr int kStun = 3;                     // EnemyReaction.h: the game's Stun outcome
constexpr uint64_t kProbeMs = 400;           // after a blow taken: did the game's reaction play?
constexpr uint64_t kProbeBeforeMs = 60;      // its move may have begun in the update before
constexpr uint64_t kForeseenGapMs = 300;     // one attack's estimates: no longer apart
constexpr uint64_t kBannerMs = 1800;
constexpr uint64_t kSummaryMs = 10000;

// gofu.txt (the XR thread writes, any thread reads).
std::mutex g_settingsLock;
Settings g_settings = Parse(false, "");
std::atomic<int> g_rank{1};

// The ward (the XR thread raises it, the game's thread takes hits and runs its time, the render
// thread copies it to draw).
std::mutex g_lock;
Ward g_ward;
std::atomic<bool> g_absorbing{false};  // g_ward.Absorbing(), for the damage step's quick look
std::atomic<bool> g_up{false};
std::atomic<uintptr_t> g_wardJin{0};   // the onryō it was raised on (a load makes a new one)

// From the damage step (the game's thread) to the camera update.
std::atomic<uint32_t> g_hitAsk{0};     // hits taken since: the knock in the hands
std::atomic<bool> g_brokeAsk{false};
std::atomic<uintptr_t> g_staggerAsk{0};

// The newest attack the game estimated while the ward stood, and since when (the game's thread):
// how long before the blow the game foresaw it.
struct Foreseen {
    Blow by;
    uint64_t first = 0, last = 0;
} g_foreseen;

// The probe of a blow taken (the damage step to the camera update, both the game's thread): does the
// onryō still flinch from a blow that did nothing (docs/JUTSU-TREE.md 8)?
struct Probe {
    uint64_t at = 0;  // 0 none
    float damage = 0.0f, health = 0.0f;
} g_probe;

std::atomic<uint32_t> g_warded{0};     // every hit taken (WardedCount)

// The 10 s line's counts.
std::atomic<uint32_t> g_hits10{0}, g_steps10{0}, g_estimates10{0}, g_burned10{0}, g_broke10{0}, g_faded10{0}, g_staggered10{0};
uint64_t g_lastSummary = 0;  // the game's thread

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

Settings SettingsNow() {
    std::lock_guard lock(g_settingsLock);
    return g_settings;
}

// The look drawn now: the paper, or the lights while its painter is not made.
bool PaperNow(const Look& look) { return look.kind == LookKind::Paper && paper::Ready(); }
bool LightsNow(const Look& look) {
    return look.kind == LookKind::Lights || (look.kind == LookKind::Paper && !paper::Ready());
}
const char* LookNow(const Look& look) {
    return look.kind == LookKind::Paper && !paper::Ready() ? "lights (the paper's painter is not made)"
                                                           : LookName(look.kind);
}

// The damage step's join (JinBuffsGame.cpp OnDamage, the game's thread), first of the lethal guards:
// the onryō's health damage, and what it is to be. Gofu.h has the rules: only a blow that lands
// burns; an estimate of one (the game's parry grade, each frame of an attack) is answered "none".
float Guard(uintptr_t jin, float damage) {
    if (!g_absorbing.load(std::memory_order_acquire) || !(damage > 0.0f)) return damage;
    const jinbuffs::DamageStep& step = jinbuffs::StepNow();
    const Blow by{step.striker, step.weapon, step.move};
    // Not known (another build's code round the call): taken as a blow, as every step was before.
    const bool lands = step.kind != jinbuffs::StepKind::Estimate;
    float most = 0.0f;
    ReadValue(jin + kMost, &most);
    const uint64_t now = GetTickCount64();
    const Settings set = SettingsNow();
    Step st;
    {
        std::lock_guard lock(g_lock);
        st = g_ward.OnDamage(by, lands, damage, most, now, set.heavyShare, set.rank);
        g_absorbing.store(g_ward.Absorbing(now), std::memory_order_release);
        g_up.store(g_ward.Up(), std::memory_order_relaxed);
    }
    if (st.took == Took::Pass) return damage;
    if (st.took == Took::Foreseen) {
        g_estimates10.fetch_add(1, std::memory_order_relaxed);
        if (!(g_foreseen.by == by) || now - g_foreseen.last > kForeseenGapMs) g_foreseen.first = now;
        g_foreseen.by = by;
        g_foreseen.last = now;
        return 0.0f;
    }
    g_steps10.fetch_add(1, std::memory_order_relaxed);
    if (st.took != Took::NewHit) return 0.0f;
    g_warded.fetch_add(1, std::memory_order_relaxed);
    g_hits10.fetch_add(1, std::memory_order_relaxed);
    g_burned10.fetch_add(static_cast<uint32_t>(st.burned), std::memory_order_relaxed);
    g_hitAsk.fetch_add(1, std::memory_order_relaxed);
    if (st.broke) {
        g_brokeAsk.store(true, std::memory_order_relaxed);
        g_broke10.fetch_add(1, std::memory_order_relaxed);
    }
    if (set.sounds > 0.0f) {
        jutsusound::Post(st.broke ? jutsusynth::Sound::GofuBreak : jutsusynth::Sound::GofuAbsorb, set.sounds);
    }
    threatcues::NoteHitOnJin(step.striker);  // the flash at the rim: from the striker's side
    if (st.stagger && step.striker) g_staggerAsk.store(step.striker, std::memory_order_relaxed);
    if (!g_probe.at) {
        g_probe.damage = damage;
        ReadValue(jin + kHealth, &g_probe.health);
        g_probe.at = now;
    }
    char seen[64] = "not foreseen";
    if (g_foreseen.by == by && now - g_foreseen.last <= kForeseenGapMs) {
        std::snprintf(seen, sizeof(seen), "foreseen %.2f s before",
                      static_cast<double>(now - g_foreseen.first) / 1000.0);
    }
    Log("%s: ABSORBED a blow of %.1f (%.0f%% of the most %.0f)%s from %llX (%s, %s): %d talisman%s burned, %d left%s",
        kName, damage, most > 0.0f ? 100.0f * damage / most : -1.0f, most, st.heavy ? ", heavy" : "",
        static_cast<unsigned long long>(step.striker), jinbuffs::StepKindName(step.kind), seen, st.burned,
        st.burned == 1 ? "" : "s", st.left, st.broke ? ": the ward BREAKS" : "");
    return 0.0f;
}

// --- The art (JutsuArts.h) -------------------------------------------------------------------------

bool Cast(const jutsu::CastIn& in) {
    const float power = in.power;
    const Settings s = SettingsNow();
    if (!s.on) {
        xr::debugpanellayer::ShowBanner("Gofu is not on (gofu.txt)", kBannerMs, ki::kYawDeg, ki::kPitchDeg);
        Log("%s: NOT cast: no gofu.txt, or it says off", kName);
        return false;
    }
    if (realhit::JinIsDead() || realhit::JinIsDowned()) {
        Log("%s: NOT cast: the onryō is down", kName);
        return false;
    }
    if (!jinbuffs::SetLethalGuard(&Guard, kGuardOrder)) {
        xr::debugpanellayer::ShowBanner("Gofu: the ward cannot be raised", kBannerMs, ki::kYawDeg, ki::kPitchDeg);
        Log("%s: NOT cast: the game's damage step could not be hooked (safe mode, or its code not found): no blow "
            "could be taken",
            kName);
        return false;
    }
    const int count = TalismansFor(s.talismans, power);
    const uint64_t now = GetTickCount64();
    int had = 0;
    {
        std::lock_guard lock(g_lock);
        had = g_ward.Raise(now, count, s.upMs);
        g_absorbing.store(true, std::memory_order_release);
        g_up.store(true, std::memory_order_relaxed);
    }
    g_wardJin.store(JinNow(), std::memory_order_relaxed);
    xr::CuePulse(0.5f, 150);
    if (s.sounds > 0.0f) jutsusound::Art(jutsusynth::Sound::GofuCast, 0.0f, s.sounds);
    char banner[64];
    std::snprintf(banner, sizeof(banner), "Gofu: %d talismans", count);
    xr::debugpanellayer::ShowBanner(banner, kBannerMs, ki::kYawDeg, ki::kPitchDeg);
    char paid[48] = "";
    if (in.pay == jutsu::Pay::Resolve) {
        const bool spent = ki::Pay(jutsu::Base(), ki::Ability::Gofu, in.ki);
        std::snprintf(paid, sizeof(paid), "; %.2f %s%s", in.ki, ki::Unit(), spent ? " spent" : " NOT spent");
    }
    char was[48] = "";
    if (had > 0) std::snprintf(was, sizeof(was), " (refreshed: it had %d)", had);
    Log("%s: UP: %d talismans, %.0f s%s%s; a blow over %.0f%% of the most health burns two; the look %s; rank %d%s%s%s",
        kName, count,
        static_cast<double>(s.upMs) / 1000.0, power > 1.0f ? " EMPOWERED (two hands)" : "", was,
        100.0f * s.heavyShare, LookNow(s.look), s.rank, s.rank >= 2 ? " (II Kaeshi: a blow taken staggers its striker)" : "",
        s.rank >= 3 ? " (III Kekkai: arrows turned away, a stub)" : "", paid);
    return true;
}

void SetSettings(bool exists, const std::string& text) {
    const Settings s = Parse(exists, text);
    {
        std::lock_guard lock(g_settingsLock);
        g_settings = s;
    }
    g_rank.store(s.rank, std::memory_order_relaxed);
    if (!s.on) {
        Log("%s: %s: the ward is not cast", kName, exists ? "gofu.txt says off" : "no gofu.txt");
    } else {
        Log("%s: gofu.txt: %d talismans (two hands %d), %.0f s, heavy over %.0f%%, rank %d; the look %s: ring %.0f cm, "
            "%.0f cm under the eyes, size x%.2f, a round in %.0f s, tilt %.2f, bright %.2f; its sounds %.2f",
            kName, s.talismans, TalismansFor(s.talismans, kTwoHandPower), static_cast<double>(s.upMs) / 1000.0,
            100.0f * s.heavyShare, s.rank, LookName(s.look.kind), s.look.ringCm, s.look.lowCm, s.look.size,
            s.look.roundS, s.look.tilt, s.look.bright, s.sounds);
    }
    if (s.badLines > 0) {
        Log("%s: %d line(s) of gofu.txt not understood, the first: \"%s\"", kName, s.badLines, s.firstBad.c_str());
    }
}

void GameStep(uintptr_t jin, bool dead, uint64_t now) {
    bool expired = false, dropped = false;
    const char* why = "";
    int left = 0, count = 0, unburned = 0;
    uint64_t upMs = 0;
    {
        std::lock_guard lock(g_lock);
        if (g_ward.Up()) {
            const uintptr_t on = g_wardJin.load(std::memory_order_relaxed);
            unburned = g_ward.left();
            if (dead || realhit::JinIsDowned()) {
                dropped = g_ward.Drop(now);
                why = "the onryō is down";
            } else if (jin && on && jin != on) {
                dropped = g_ward.Drop(now);
                why = "a load: a new onryō";
            } else {
                expired = g_ward.Expire(now);
            }
        }
        g_absorbing.store(g_ward.Absorbing(now), std::memory_order_release);
        g_up.store(g_ward.Up(), std::memory_order_relaxed);
        left = g_ward.left();
        count = g_ward.count();
        upMs = g_ward.endsAt() > g_ward.raisedAt() ? g_ward.endsAt() - g_ward.raisedAt() : 0;
    }
    if (expired) {
        g_faded10.fetch_add(1, std::memory_order_relaxed);
        const float loud = SettingsNow().sounds;
        if (loud > 0.0f) jutsusound::Post(jutsusynth::Sound::GofuBreak, 0.45f * loud);
        xr::CuePulse(0.2f, 80);
        Log("%s: the ward FADES (its %.0f s): %d talisman%s unburned", kName, static_cast<double>(upMs) / 1000.0,
            unburned, unburned == 1 ? "" : "s");
    }
    if (dropped) Log("%s: the ward is DROPPED (%s): %d talismans unburned", kName, why, unburned);
    if (g_hitAsk.exchange(0, std::memory_order_relaxed) > 0) xr::CuePulse(0.55f, 90);  // the ward's knock
    if (g_brokeAsk.exchange(false, std::memory_order_relaxed)) {
        xr::CuePulse(0.9f, 220);
        xr::debugpanellayer::ShowBanner("Gofu: the ward breaks", kBannerMs, ki::kYawDeg, ki::kPitchDeg);
    }
    if (const uintptr_t striker = g_staggerAsk.exchange(0, std::memory_order_relaxed)) {
        const bool ok = jin && !dead && enemyreaction::OnAsked(striker, jin, kStun, "Gofu's Kaeshi");
        if (ok) g_staggered10.fetch_add(1, std::memory_order_relaxed);
        Log("%s: II Kaeshi: the striker %llX %s", kName, static_cast<unsigned long long>(striker),
            ok ? "STAGGERED (the game's Stun)" : "not staggered (the game did not take the reaction)");
    }
    // Does the game's reaction still play for a blow of no damage? (Only logged.)
    if (g_probe.at && (dead || !jin)) g_probe = Probe();
    if (g_probe.at && now - g_probe.at >= kProbeMs) {
        const uint64_t move = realhit::LastJinMoveStartMs();
        const bool began = move + kProbeBeforeMs >= g_probe.at && move <= g_probe.at + kProbeMs;
        float health = 0.0f;
        ReadValue(jin + kHealth, &health);
        char said[64] = "no move of the samurai's began: NO hit reaction";
        if (began) {
            std::snprintf(said, sizeof(said), "a move began %+lld ms from it: the reaction PLAYED",
                          static_cast<long long>(move) - static_cast<long long>(g_probe.at));
        }
        Log("%s: probe: the blow of %.1f taken: %s; health %.1f -> %.1f", kName, g_probe.damage, said, g_probe.health,
            health);
        g_probe = Probe();
    }
    // Every 10 s while it stands or did anything.
    if (!g_lastSummary) g_lastSummary = now;
    if (now - g_lastSummary >= kSummaryMs) {
        g_lastSummary = now;
        const uint32_t hits = g_hits10.exchange(0), steps = g_steps10.exchange(0), burned = g_burned10.exchange(0);
        const uint32_t estimates = g_estimates10.exchange(0);
        const uint32_t broke = g_broke10.exchange(0), faded = g_faded10.exchange(0), staggered = g_staggered10.exchange(0);
        if (left > 0 || hits || broke || faded || estimates) {
            float leftS = 0.0f;
            {
                std::lock_guard lock(g_lock);
                leftS = g_ward.LeftS(now);
            }
            Log("%s 10 s: the ward %s (%d of %d left, %.0f s more); %u blows taken (%u landing steps), "
                "%u estimates answered with none, %u talismans burned, %u broke, %u faded, %u staggered",
                kName, left > 0 ? "STANDS" : "is down", left, count, leftS, hits, steps, estimates, burned, broke, faded,
                staggered);
        }
    }
}

// Its name, signs, cost, power and school's cast sound are its row of Jutsu.h's kSpellTable. Its sign
// while it stands refreshes it (no `end`).
const bool g_registered = jutsu::Register({.id = "gofu", .cast = &Cast, .gameStep = &GameStep});

}  // namespace

void ReadSettings(const std::wstring& dir) {
    static jutsu::ArtSwitch file;
    if (file.Changed(dir, L"gofu.txt", GetTickCount64())) SetSettings(file.exists(), file.text());
}

uint32_t WardedCount() { return g_warded.load(std::memory_order_relaxed); }

bool TurnsArrows() {
    std::lock_guard lock(g_lock);
    return gofu::TurnsArrows(g_ward, g_rank.load(std::memory_order_relaxed));
}

namespace {
Ward WardNow() {
    std::lock_guard lock(g_lock);
    return g_ward;
}
}  // namespace

bool WardPapers(uint64_t now, const float camera[16], paper::Scene* out) {
    *out = paper::Scene();
    const Look look = SettingsNow().look;
    return camera && PaperNow(look) && Papers(WardNow(), now, camera, look, out);
}

bool WardScene(uint64_t now, const float camera[16], flame::Scene* out) {
    *out = flame::Scene();
    const Look look = SettingsNow().look;
    return camera && LightsNow(look) && Scene(WardNow(), now, camera, out, look);
}

bool WardBurst(uint64_t now, const float camera[16], sparks::Burst* out, float* age) {
    *out = sparks::Burst();
    *age = -1.0f;
    Look look = SettingsNow().look;
    if (!camera || look.kind == LookKind::None) return false;
    if (LightsNow(look)) look.kind = LookKind::Lights;
    return Burst(WardNow(), now, camera, out, age, look);
}

}  // namespace tsv::gofu
