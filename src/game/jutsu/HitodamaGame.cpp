#include "game/jutsu/HitodamaGame.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "game/IntroHorde.h"
#include "game/JutsuArts.h"
#include "game/JutsuGame.h"
#include "game/JutsuSound.h"
#include "game/KiGame.h"
#include "game/RealHit.h"
#include "game/jutsu/ArtSwitch.h"
#include "xr/DebugPanelLayer.h"
#include "xr/HeadTracking.h"

namespace tsv::hitodama {
namespace {

constexpr uintptr_t kHealth = 0x1974;  // the onryō's health (RealHit.cpp kHealth, GenjutsuGame.cpp)
constexpr uintptr_t kMost = 0x1970;    // its most health
constexpr uintptr_t kPlace = 0x180;    // a person's feet, the world (cm)
constexpr uint64_t kBannerMs = 1500;
constexpr uint64_t kSummaryMs = 10000;

// hitodama.txt (the XR thread writes, any thread reads).
std::mutex g_settingsLock;
Settings g_settings = Parse(false, "");

// The heal (the XR thread starts it, the game's thread writes it, the render thread draws it).
std::mutex g_lock;
Flow g_flow;
Soul g_souls[kMostTongues];
int g_soulCount = 0;
uint64_t g_soulStart = 0;     // the cast (the souls' time), 0 none
uint64_t g_soulMs = kHealMs;
float g_startHealth = 0.0f;   // for the line at the end
float g_plannedPoints = 0.0f;
uintptr_t g_flowJin = 0;

// II: the slain (any thread notes, the XR thread counts at a cast).
std::mutex g_slainLock;
Slain g_slain;

// The 10 s line's counts.
std::atomic<uint32_t> g_casts10{0}, g_refused10{0};
std::atomic<float> g_healed10{0.0f};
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

bool WriteHealth(uintptr_t jin, float to) {
    __try {
        *reinterpret_cast<volatile float*>(jin + kHealth) = to;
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

void AddHealed(float v) {
    float was = g_healed10.load(std::memory_order_relaxed);
    while (!g_healed10.compare_exchange_weak(was, was + v, std::memory_order_relaxed)) {
    }
}

// Never silent: the refusal's banner (the caller's three soft pulses follow) and one line.
bool Refuse(const char* banner, const char* why) {
    g_refused10.fetch_add(1, std::memory_order_relaxed);
    xr::debugpanellayer::ShowBanner(banner, kBannerMs, ki::kYawDeg, ki::kPitchDeg);
    Log("%s: REFUSED: %s: nothing spent", kName, why);
    return false;
}

// --- The art (JutsuArts.h) -------------------------------------------------------------------------

bool Cast(const jutsu::CastIn& in) {
    const float power = in.power;
    const Settings s = SettingsNow();
    if (!s.on) return Refuse("Hitodama is not on (hitodama.txt)", "no hitodama.txt, or it says off");
    if (realhit::JinIsDead() || realhit::JinIsDowned()) return Refuse("Hitodama: the onry\xC5\x8D is down", "the onryō is down");
    const uintptr_t jin = JinNow();
    float health = 0.0f, most = 0.0f;
    if (!jin || !ReadValue(jin + kHealth, &health) || !ReadValue(jin + kMost, &most) || !std::isfinite(health) ||
        !std::isfinite(most) || !(most > 0.0f)) {
        return Refuse("Hitodama: no wounds to close", "the onryō's health was not read");
    }
    if (Full(health, most)) {
        char why[96];
        std::snprintf(why, sizeof(why), "full health (%.1f of %.1f)", health, most);
        return Refuse("Hitodama: you are whole", why);
    }
    {
        std::lock_guard lock(g_lock);
        if (g_flow.Flowing()) return Refuse("Hitodama: the souls are still coming", "a heal is already flowing");
    }
    // II: the slain near the onryō, now.
    float feet[3] = {};
    const bool placed = ReadValue(jin + kPlace, &feet);
    const uint64_t now = GetTickCount64();
    float bodies[kMostBodies][3] = {};
    int slain = 0, shown = 0;
    if (s.rank >= 2 && placed) {
        std::lock_guard lock(g_slainLock);
        slain = g_slain.Near(feet, now, kSlainCm, kSlainMs, bodies, kMostBodies);
        shown = slain < kMostBodies ? slain : kMostBodies;
    }
    const Plan plan = PlanFor(most, power, s.share, s.rank, slain);
    const int souls = power > 1.0f ? kMostSouls : kSouls;
    {
        std::lock_guard lock(g_lock);
        g_flow.Start(now, plan.points, s.healMs, s.rank >= 3);
        g_soulCount = MakeSouls(souls, static_cast<float>(now % 6283) / 1000.0f, bodies, shown, g_souls, s.souls);
        g_soulStart = now;
        g_soulMs = s.healMs;
        g_startHealth = health;
        g_plannedPoints = plan.points;
        g_flowJin = jin;
    }
    g_casts10.fetch_add(1, std::memory_order_relaxed);
    xr::CuePulse(0.35f, 300);
    if (s.sounds > 0.0f) jutsusound::Art(jutsusynth::Sound::HitodamaSwell, 0.0f, s.sounds);
    char banner[64];
    std::snprintf(banner, sizeof(banner), "Hitodama: +%.0f%%", 100.0f * (plan.share + plan.bonus));
    xr::debugpanellayer::ShowBanner(banner, kBannerMs, ki::kYawDeg, ki::kPitchDeg);
    char paid[48] = "";
    if (in.pay == jutsu::Pay::Resolve) {
        const bool spent = ki::Pay(jutsu::Base(), ki::Ability::Hitodama, in.ki);
        std::snprintf(paid, sizeof(paid), "; %.2f %s%s", in.ki, ki::Unit(), spent ? " spent" : " NOT spent");
    }
    char two[48] = "";
    if (s.rank >= 2) std::snprintf(two, sizeof(two), "; II Shiry\xC5\x8D: %d slain near, +%.0f%%", slain, 100.0f * plan.bonus);
    Log("%s: CAST: %.0f%% of the most health over %.1f s (%.1f of %.1f, from %.1f)%s%s%s; %d soul flames%s%s", kName,
        100.0f * (plan.share + plan.bonus), static_cast<double>(s.healMs) / 1000.0, plan.points, most, health,
        power > 1.0f ? "; EMPOWERED (two hands) x1.5" : "", two,
        s.rank >= 3 ? "; III Nagori: then 1% a second for 15 s" : "", souls + shown,
        shown > 0 ? " (some from the fallen)" : "", paid);
    return true;
}

void SetSettings(bool exists, const std::string& text) {
    const Settings s = Parse(exists, text);
    {
        std::lock_guard lock(g_settingsLock);
        g_settings = s;
    }
    if (!s.on) {
        Log("%s: %s: the heal is not cast", kName, exists ? "hitodama.txt says off" : "no hitodama.txt");
    } else {
        Log("%s: hitodama.txt: %.0f%% of the most health (two hands %.1f%%) over %.1f s, rank %d; the souls %s, from "
            "%.0f to %.0f cm, size x%.2f, bright %.2f; its sounds %.2f",
            kName, 100.0f * s.share, 100.0f * s.share * kTwoHandPower, static_cast<double>(s.healMs) / 1000.0, s.rank,
            s.look ? "drawn" : "not drawn", s.souls.nearCm, s.souls.farCm, s.souls.size, s.souls.bright, s.sounds);
    }
    if (s.badLines > 0) {
        Log("%s: %d line(s) of hitodama.txt not understood, the first: \"%s\"", kName, s.badLines, s.firstBad.c_str());
    }
}

void GameStep(uintptr_t jin, bool dead, uint64_t now) {
    bool busy = false;
    uintptr_t on = 0;
    {
        std::lock_guard lock(g_lock);
        busy = g_flow.Busy();
        on = g_flowJin;
    }
    if (busy) {
        const char* stop = nullptr;
        if (dead || realhit::JinIsDowned()) stop = "the onryō is down";
        if (jin && on && jin != on) stop = "a load: a new onryō";
        if (!jin) stop = "the onryō is not found";
        float health = 0.0f, most = 0.0f;
        if (!stop && (!ReadValue(jin + kHealth, &health) || !ReadValue(jin + kMost, &most))) stop = "its health was not read";
        if (stop) {
            float healed = 0.0f;
            {
                std::lock_guard lock(g_lock);
                healed = g_flow.healed();
                g_flow.Stop();
                g_soulStart = 0;
            }
            Log("%s: the heal STOPS (%s) after %.1f", kName, stop, healed);
        } else {
            bool done = false;
            float to = health;
            bool mending = false;
            float healed = 0.0f, start = 0.0f, planned = 0.0f;
            uint64_t ms = 0;
            {
                std::lock_guard lock(g_lock);
                const float before = g_flow.healed();
                to = g_flow.Step(now, health, most, &done);
                mending = g_flow.Mending();
                healed = g_flow.healed();
                if (to > health && !WriteHealth(jin, to)) {
                    // Not written: the flow's count back, so the end line says what really went.
                    healed = before;
                    to = health;
                }
                start = g_startHealth;
                planned = g_plannedPoints;
                ms = g_flow.healMs();
            }
            if (to > health) AddHealed(to - health);
            if (done) {
                Log("%s: healed %.1f -> %.1f of %.1f over %.1f s (%.1f of the %.1f planned%s)%s", kName, start, to, most,
                    static_cast<double>(ms) / 1000.0, healed, planned,
                    healed + 0.05f < planned ? ": the rest past the most, or hits taken" : "",
                    mending ? "; III Nagori: 1% a second for 15 s now" : "");
                xr::CuePulse(0.25f, 120);
            }
        }
    }
    {
        std::lock_guard lock(g_lock);
        // The souls are drawn a moment past the heal's end, then let go.
        if (g_soulStart && !g_flow.Flowing() && now > g_soulStart && now - g_soulStart > g_soulMs + 500) g_soulStart = 0;
    }
    if (!g_lastSummary) g_lastSummary = now;
    if (now - g_lastSummary >= kSummaryMs) {
        g_lastSummary = now;
        const uint32_t casts = g_casts10.exchange(0), refused = g_refused10.exchange(0);
        const float healed = g_healed10.exchange(0.0f);
        bool mending = false;
        {
            std::lock_guard lock(g_lock);
            mending = g_flow.Mending();
        }
        if (casts || refused || healed > 0.0f || mending) {
            Log("%s 10 s: %u cast, %u refused, %.1f health given%s", kName, casts, refused, healed,
                mending ? " (III Nagori mending)" : "");
        }
    }
}

// Its name, signs, cost, power and school's cast sound are its row of Jutsu.h's kSpellTable.
const bool g_registered = jutsu::Register({.id = "hitodama", .cast = &Cast, .gameStep = &GameStep});

}  // namespace

void ReadSettings(const std::wstring& dir) {
    static jutsu::ArtSwitch file;
    if (file.Changed(dir, L"hitodama.txt", GetTickCount64())) SetSettings(file.exists(), file.text());
}

void NoteSlain(uintptr_t person) {
    float at[3] = {};
    if (!person || !ReadValue(person + kPlace, &at)) return;
    std::lock_guard lock(g_slainLock);
    g_slain.Note(at, GetTickCount64());
}

bool SoulScene(uint64_t now, const float camera[16], flame::Scene* out) {
    *out = flame::Scene();
    const Settings s = SettingsNow();
    if (!s.look || !camera) return false;
    Soul souls[kMostTongues];
    int count = 0;
    uint64_t start = 0, ms = kHealMs;
    {
        std::lock_guard lock(g_lock);
        if (!g_soulStart) return false;
        count = g_soulCount;
        for (int i = 0; i < count; ++i) souls[i] = g_souls[i];
        start = g_soulStart;
        ms = g_soulMs;
    }
    return Scene(souls, count, start, ms, now, camera, out, s.souls);
}

}  // namespace tsv::hitodama
