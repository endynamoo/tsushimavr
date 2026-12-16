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
#include "game/JutsuGame.h"
#include "game/JutsuSound.h"
#include "game/Ki.h"
#include "game/RealHit.h"
#include "game/jutsu/ArtStub.h"
#include "xr/DebugPanelLayer.h"
#include "xr/HeadTracking.h"

namespace tsv::gofu {
namespace {

constexpr uintptr_t kMost = 0x1970;          // the onryō's most health (GenjutsuGame.cpp)
constexpr int kGuardOrder = -100;            // first in the lethal guards' chain: before Genjutsu
constexpr int kStun = 3;                     // EnemyReaction.h: the game's Stun outcome
constexpr uint64_t kAttackerFreshMs = 1500;  // Kaeshi's striker counts this long
constexpr uint64_t kBannerMs = 1800;
constexpr uint64_t kSummaryMs = 10000;

// gofu.txt (the XR thread writes, any thread reads).
std::mutex g_settingsLock;
Settings g_settings = Parse(false, "");
std::atomic<bool> g_look{true};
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
std::atomic<uintptr_t> g_attacker{0};
std::atomic<uint64_t> g_attackerAt{0};
std::atomic<uint32_t> g_warded{0};     // every hit taken (WardedCount)

// The 10 s line's counts.
std::atomic<uint32_t> g_hits10{0}, g_steps10{0}, g_burned10{0}, g_broke10{0}, g_faded10{0}, g_staggered10{0};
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

// The damage step's join (JinBuffsGame.cpp OnDamage, the game's thread), first of the lethal guards:
// the onryō's health damage, and what it is to be.
float Guard(uintptr_t jin, float damage) {
    if (!g_absorbing.load(std::memory_order_acquire) || !(damage > 0.0f)) return damage;
    float most = 0.0f;
    ReadValue(jin + kMost, &most);
    const uint64_t now = GetTickCount64();
    float heavy = kHeavyShare;
    {
        std::lock_guard lock(g_settingsLock);
        heavy = g_settings.heavyShare;
    }
    const int rank = g_rank.load(std::memory_order_relaxed);
    Step st;
    {
        std::lock_guard lock(g_lock);
        st = g_ward.OnDamage(damage, most, now, heavy, rank);
        g_absorbing.store(g_ward.Absorbing(now), std::memory_order_release);
        g_up.store(g_ward.Up(), std::memory_order_relaxed);
    }
    if (st.took == Took::Pass) return damage;
    g_steps10.fetch_add(1, std::memory_order_relaxed);
    if (st.took == Took::NewHit) {
        g_warded.fetch_add(1, std::memory_order_relaxed);
        g_hits10.fetch_add(1, std::memory_order_relaxed);
        g_burned10.fetch_add(static_cast<uint32_t>(st.burned), std::memory_order_relaxed);
        g_hitAsk.fetch_add(1, std::memory_order_relaxed);
        if (st.broke) {
            g_brokeAsk.store(true, std::memory_order_relaxed);
            g_broke10.fetch_add(1, std::memory_order_relaxed);
        }
        if (SettingsNow().sounds) {
            jutsusound::Post(st.broke ? jutsusynth::Sound::GofuBreak : jutsusynth::Sound::GofuAbsorb);
        }
        const uintptr_t by = g_attacker.load(std::memory_order_relaxed);
        const uint64_t byAt = g_attackerAt.load(std::memory_order_relaxed);
        const bool fresh = by && byAt && now >= byAt && now - byAt <= kAttackerFreshMs;
        if (st.stagger && fresh) g_staggerAsk.store(by, std::memory_order_relaxed);
        Log("%s: ABSORBED a hit of %.1f (%.0f%% of the most %.0f)%s from %llX: %d talisman%s burned, %d left%s", kName,
            damage, most > 0.0f ? 100.0f * damage / most : -1.0f, most, st.heavy ? ", heavy" : "",
            static_cast<unsigned long long>(fresh ? by : 0), st.burned, st.burned == 1 ? "" : "s", st.left,
            st.broke ? ": the ward BREAKS" : "");
    }
    return 0.0f;
}

// --- The arts' stub's row ------------------------------------------------------------------------

bool Start(float power) {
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
    if (s.sounds) jutsusound::Art(jutsusynth::Sound::GofuCast);
    char banner[64];
    std::snprintf(banner, sizeof(banner), "Gofu: %d talismans", count);
    xr::debugpanellayer::ShowBanner(banner, kBannerMs, ki::kYawDeg, ki::kPitchDeg);
    char was[48] = "";
    if (had > 0) std::snprintf(was, sizeof(was), " (refreshed: it had %d)", had);
    Log("%s: UP: %d talismans, %.0f s%s%s; a hit over %.0f%% of the most health burns two; rank %d%s%s", kName, count,
        static_cast<double>(s.upMs) / 1000.0, power > 1.0f ? " EMPOWERED (two hands)" : "", was,
        100.0f * s.heavyShare, s.rank, s.rank >= 2 ? " (II Kaeshi: a blow taken staggers its striker)" : "",
        s.rank >= 3 ? " (III Kekkai: arrows turned away, a stub)" : "");
    return true;
}

float CostNow() { return SettingsNow().cost; }
float PowerNow() { return kTwoHandPower; }

void SetSettings(bool exists, const std::string& text) {
    const Settings s = Parse(exists, text);
    {
        std::lock_guard lock(g_settingsLock);
        g_settings = s;
    }
    g_look.store(s.look, std::memory_order_relaxed);
    g_rank.store(s.rank, std::memory_order_relaxed);
    if (!s.on) {
        Log("%s: %s: the ward is not cast", kName, exists ? "gofu.txt says off" : "no gofu.txt");
    } else {
        Log("%s: gofu.txt: %d talismans (two hands %d), %.0f s, heavy over %.0f%%, cost %.2f Ki, rank %d, the look %s, "
            "the sounds %s",
            kName, s.talismans, TalismansFor(s.talismans, kTwoHandPower), static_cast<double>(s.upMs) / 1000.0,
            100.0f * s.heavyShare, s.cost, s.rank, s.look ? "drawn" : "none", s.sounds ? "played" : "none");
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
        if (SettingsNow().sounds) jutsusound::Post(jutsusynth::Sound::GofuBreak, 0.45f);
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
        const bool ok = jin && !dead && enemyreaction::OnKicked(striker, jin, kStun);
        if (ok) g_staggered10.fetch_add(1, std::memory_order_relaxed);
        Log("%s: II Kaeshi: the striker %llX %s", kName, static_cast<unsigned long long>(striker),
            ok ? "STAGGERED (the game's Stun)" : "not staggered (the game did not take the reaction)");
    }
    // Every 10 s while it stands or did anything.
    if (!g_lastSummary) g_lastSummary = now;
    if (now - g_lastSummary >= kSummaryMs) {
        g_lastSummary = now;
        const uint32_t hits = g_hits10.exchange(0), steps = g_steps10.exchange(0), burned = g_burned10.exchange(0);
        const uint32_t broke = g_broke10.exchange(0), faded = g_faded10.exchange(0), staggered = g_staggered10.exchange(0);
        if (left > 0 || hits || broke || faded) {
            float leftS = 0.0f;
            {
                std::lock_guard lock(g_lock);
                leftS = g_ward.LeftS(now);
            }
            Log("%s 10 s: the ward %s (%d of %d left, %.0f s more); %u hits taken (%u damage steps), %u talismans "
                "burned, %u broke, %u faded, %u staggered",
                kName, left > 0 ? "STANDS" : "is down", left, count, leftS, hits, steps, burned, broke, faded,
                staggered);
        }
    }
}

// The art's one registration (ArtStub.h; A1's API replaces it at the merge).
const bool g_registered = jutsu::artstub::Table().Register({
    .id = "gofu",
    .name = "Gofu",
    .kanji = "\xE8\xAD\xB7\xE7\xAC\xA6",  // 護符
    .school = "spirit",
    .twoHands = "R-90 L+90",
    .oneHand = "back, in",
    .says = "Three talismans circle you. Each one takes a blow meant for you",
    .file = L"gofu.txt",
    .start = &Start,
    .cost = &CostNow,
    .power = &PowerNow,
    .settings = &SetSettings,
    .gameStep = &GameStep,
});

}  // namespace

bool Absorbing() { return g_absorbing.load(std::memory_order_acquire); }

void NoteAttacker(uintptr_t attacker) {
    if (!attacker) return;
    g_attacker.store(attacker, std::memory_order_relaxed);
    g_attackerAt.store(GetTickCount64(), std::memory_order_relaxed);
}

uint32_t WardedCount() { return g_warded.load(std::memory_order_relaxed); }

bool TurnsArrows() {
    std::lock_guard lock(g_lock);
    return gofu::TurnsArrows(g_ward, g_rank.load(std::memory_order_relaxed));
}

bool WardScene(uint64_t now, const float camera[16], flame::Scene* out) {
    *out = flame::Scene();
    if (!g_look.load(std::memory_order_relaxed) || !camera) return false;
    Ward w;
    {
        std::lock_guard lock(g_lock);
        w = g_ward;
    }
    return Scene(w, now, camera, out);
}

bool WardBurst(uint64_t now, const float camera[16], sparks::Burst* out, float* age) {
    *out = sparks::Burst();
    *age = -1.0f;
    if (!g_look.load(std::memory_order_relaxed) || !camera) return false;
    Ward w;
    {
        std::lock_guard lock(g_lock);
        w = g_ward;
    }
    return Burst(w, now, camera, out, age);
}

}  // namespace tsv::gofu
