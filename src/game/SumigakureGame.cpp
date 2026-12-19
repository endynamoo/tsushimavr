#include "game/SumigakureGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "game/CameraProbe.h"
#include "game/CutsceneSkipGame.h"
#include "game/JutsuArts.h"
#include "game/JutsuGame.h"
#include "game/JutsuSound.h"
#include "game/KanashibariGame.h"
#include "game/KiGame.h"
#include "game/RoomMove.h"
#include "game/SmokeAtPoint.h"
#include "game/SmokeAtPointGame.h"
#include "game/SneakNotice.h"
#include "xr/HeadTracking.h"

namespace tsv::sumigakure {
namespace {

using jutsu::Pay;
using jutsu::Spell;
using jutsusynth::Sound;

constexpr uintptr_t kPlace = 0x180;  // a person's feet, the world (cm)
constexpr uintptr_t kHitAmount = 0x94;
constexpr uint64_t kAskFreshMs = 1000;
constexpr uint64_t kFeetFreshMs = 500;  // the look without a camera update this long: not drawn
constexpr uint64_t kLogEveryMs = 10000;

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

std::mutex g_lock;  // everything here but the atomics
Settings g_settings;
Cloak g_cloak;
struct Asked {
    jutsu::CastIn in;
    uint64_t at = 0;  // 0: none
};
Asked g_ask;
uintptr_t g_jin = 0;  // as the last camera update had it, with its feet
float g_feet[3] = {};
uint64_t g_feetAt = 0;

std::atomic<bool> g_cloaked{false};
std::atomic<bool> g_struck{false}, g_castOther{false};
std::atomic<uint32_t> g_scenes{0};
std::atomic<int> g_caps{0}, g_wispCount{0};

Settings Current() {
    std::lock_guard lock(g_lock);
    return g_settings;
}

// --- The smoke (Kemuri's, taken over from JutsuGame.cpp) ---------------------------------------------

// The game's smoke bomb at the onryō's feet, set off at once; three of them with two hands. The
// cost as the gate decided it. False (refunded, said): none was made.
bool SetOffSmoke(const Asked& ask, uintptr_t jin, bool dead, uint64_t now, const float feet[3], bool feetRead) {
    const auto refuse = [](const char* why) {
        jutsu::Refund(Spell::Sumigakure, why);
        xr::CuePulse(0.2f, 40);
        return false;
    };
    if (now > ask.at && now - ask.at > kAskFreshMs) return refuse("its ask went stale (the camera update did not run)");
    if (!jin || dead || !feetRead) {
        return refuse(!jin ? "the samurai is not found" : dead ? "the samurai is dead" : "the samurai's place not read");
    }
    bool fused = false;
    if (!smokeatpoint::Ready(&fused) || !fused) {
        return refuse("the game's smoke bomb code was not found (SmokeAtPoint)");
    }
    if (!smokeatpoint::Spawn(smokeatpoint::kAmmoSmoke, feet, smokeatpoint::kLiftDefault, 0.0f,
                             "sumigakure at the samurai's feet")) {
        return refuse("the game made no smoke bomb");
    }
    const int bombs = ask.in.empowered ? 3 : 1;
    int made = 1;
    for (int i = 1; i < bombs; ++i) {
        const float at[3] = {feet[0] + (i == 1 ? jutsu::kKemuriSpreadCm : -jutsu::kKemuriSpreadCm), feet[1], feet[2]};
        if (smokeatpoint::Spawn(smokeatpoint::kAmmoSmoke, at, smokeatpoint::kLiftDefault, 0.0f,
                                "sumigakure, empowered, beside the samurai")) {
            ++made;
        }
    }
    char paid[128] = "";
    if (ask.in.pay == Pay::SmokeBomb) {
        int left = -1;
        const int had = camera::SmokeBombCount();
        const bool spent = camera::SpendSmokeBomb(&left);
        std::snprintf(paid, sizeof(paid), "one smoke bomb: %d -> %d%s", had, left,
                      spent ? "" : " (the spend FAILED: free)");
    } else if (ask.in.pay == Pay::Resolve) {
        const bool spent = ki::Pay(jutsu::Base(), ki::Ability::Sumigakure, ask.in.ki);
        std::snprintf(paid, sizeof(paid), "no smoke bomb: %.1f %s%s", ask.in.ki, ki::Unit(),
                      spent ? " spent" : " NOT spent (the spend failed)");
    } else {
        std::snprintf(paid, sizeof(paid), "%s", jutsu::PayName(ask.in.pay));
    }
    xr::CuePulse(0.45f, 350);  // a low long pulse on both hands
    Log("%s: %d of %d of the game's smoke bombs set off at the samurai's feet (%.0f, %.0f, %.0f) %.2f s after the sign; "
        "the cost: %s",
        kName, made, bombs, feet[0], feet[1], feet[2], (now > ask.at ? now - ask.at : 0) / 1000.0, paid);
    return true;
}

// --- The camera update (the art's game step) ---------------------------------------------------------

void Step(uintptr_t jin, bool dead, uint64_t now) {
    static uint64_t lastLog = 0;
    float feet[3] = {};
    const bool feetRead = jin && ReadValue(jin + kPlace, &feet) && std::isfinite(feet[0] + feet[1] + feet[2]);
    Asked ask;
    Settings s;
    {
        std::lock_guard lock(g_lock);
        ask = g_ask;
        g_ask = Asked();
        s = g_settings;
        s.rank = jutsu::RankNow(Spell::Sumigakure, s.rank);
        if (feetRead) {
            g_jin = jin;
            std::memcpy(g_feet, feet, sizeof(g_feet));
            g_feetAt = now;
        }
    }
    if (ask.at && SetOffSmoke(ask, jin, dead, now, feet, feetRead)) {
        if (!s.on) {
            Log("%s: sumigakure.txt is not there (or says off): the old Kemuri, its smoke alone", kName);
        } else {
            const uint64_t lasts = DurationMs(s, ask.in.power * ask.in.classPower);  // x the class's school
            g_struck.store(false, std::memory_order_relaxed);
            g_castOther.store(false, std::memory_order_relaxed);
            {
                std::lock_guard lock(g_lock);
                g_cloak.Begin(now, lasts);
            }
            g_cloaked.store(true, std::memory_order_relaxed);
            sneak::SuppressNoticeUntil(now + lasts, s.notice, s.nearCm);
            lastLog = now;
            Log("%s: the ink for %.1f s (notice x%.2f past %.1f m; it ends at a strike %d, another art, a sprint %d); "
                "rank %d: II Sumi-nagare %s, III Sumi-uchi (an aware enemy assassinated) NOT built",
                kName, lasts / 1000.0, s.notice, s.nearCm / 100.0f, s.strikeEnds ? 1 : 0,
                s.sprintEnds && s.rank < 2 ? 1 : 0, s.rank, s.rank >= 2 ? "learned" : "not learned");
        }
    }
    End end = End::None;
    uint64_t lasted = 0, until = 0;
    {
        std::lock_guard lock(g_lock);
        if (!g_cloak.up()) return;
        Cloak::In in;
        in.now = now;
        in.on = s.on;
        in.struck = g_struck.exchange(false, std::memory_order_relaxed);
        in.cast = g_castOther.exchange(false, std::memory_order_relaxed);
        in.speed = roommove::JinSpeed();
        in.dead = dead;
        in.scene = clockslot::CutsceneNow(now);
        end = g_cloak.Update(in, s);
        lasted = now - g_cloak.openAt();
        until = g_cloak.until();
    }
    if (end != End::None) {
        g_cloaked.store(false, std::memory_order_relaxed);
        const uint32_t slowed = sneak::SuppressNoticeUntil(0, 1.0f, 0.0f);
        if (end != End::Dead && end != End::Scene) jutsusound::Post(Sound::SumiOut, 1.0f);
        xr::CuePulse(0.25f, 120);
        Log("%s: the ink lifts after %.1f s (%s): %u fills of the enemies' awareness slowed; the ink drawn in %u pairs "
            "(%d capsules of the hands and the blade, %d wisps)",
            kName, lasted / 1000.0, EndName(end), slowed, g_scenes.exchange(0, std::memory_order_relaxed),
            g_caps.load(std::memory_order_relaxed), g_wispCount.load(std::memory_order_relaxed));
    } else if (now - lastLog >= kLogEveryMs) {
        lastLog = now;
        Log("%s 10 s: in the ink for %.1f s, %.1f s left", kName, lasted / 1000.0,
            until > now ? (until - now) / 1000.0 : 0.0);
    }
}

bool Cast(const jutsu::CastIn& in) {
    std::lock_guard lock(g_lock);
    g_ask.in = in;
    g_ask.at = GetTickCount64();
    return true;
}

const bool g_registered = jutsu::Register({.id = "sumigakure", .cast = Cast, .gameStep = Step, .sound = Sound::SumiIn,
                                           .what = "the ink smoke"});

}  // namespace

void SetSettings(bool exists, const std::string& text) {
    const Settings s = Parse(exists, text);
    {
        std::lock_guard lock(g_lock);
        g_settings = s;
    }
    if (!s.on) {
        Log("%s: %s %s: the old Kemuri (the game's smoke bomb at the feet, no ink)", kName, kFile,
            exists ? "says off" : "is not there");
    } else {
        Log("%s: %s there: ON: %.1f s (two hands %.1f s), notice x%.2f past %.1f m, a strike ends it %d, a sprint %d; "
            "the edges' ink %.2f, the hands in ink %d, %d wisps; rank %d",
            kName, kFile, DurationMs(s, 1.0f) / 1000.0,
            DurationMs(s, jutsu::PowerOf(Spell::Sumigakure, true)) / 1000.0, s.notice, s.nearCm / 100.0f,
            s.strikeEnds ? 1 : 0, s.sprintEnds && s.rank < 2 ? 1 : 0, s.edge, s.hands ? 1 : 0, s.wisps, s.rank);
    }
    if (s.badLines > 0) {
        Log("%s: %d line(s) of %s not understood, the first: \"%s\"", kName, s.badLines, kFile, s.firstBad.c_str());
    }
}

bool Cloaked() { return g_cloaked.load(std::memory_order_relaxed); }

void NoteCast(bool own) {
    if (!own && Cloaked()) g_castOther.store(true, std::memory_order_relaxed);
}

void OnStrike(uintptr_t target, uintptr_t hit) {
    if (!target || !Cloaked()) return;
    float amount = 0.0f;
    if (ReadValue(hit + kHitAmount, &amount) && amount < 0.0f) g_struck.store(true, std::memory_order_relaxed);
}

bool InkScene(uint64_t now, realm::Scene* out) {
    out->strength = 0.0f;
    out->capCount = 0;
    out->particleCount = 0;
    Settings s;
    uint64_t openAt = 0, closeAt = 0;
    bool cut = false;
    uintptr_t jin = 0;
    float feet[3] = {};
    {
        std::lock_guard lock(g_lock);
        openAt = g_cloak.openAt();
        if (!openAt || g_feetAt == 0 || now - g_feetAt > kFeetFreshMs) return false;
        closeAt = g_cloak.closeAt();
        cut = g_cloak.cut();
        s = g_settings;
        s.rank = jutsu::RankNow(Spell::Sumigakure, s.rank);
        jin = g_jin;
        std::memcpy(feet, g_feet, sizeof(feet));
    }
    const float weight = InkWeight(openAt, closeAt, cut, now);
    if (!(weight > 0.0f)) return false;
    out->strength = weight;
    out->time = realm::ShaderTime(now);
    out->look = InkLook(s);
    out->sunKnown = false;
    out->ink = true;
    for (float& w : out->bodyWeight) w = 0.0f;
    const int caps = s.hands ? kanashibari::OwnCaps(jin, out) : 0;
    out->particleCount = Wisps(feet, s.wisps, static_cast<float>(now - openAt) / 1000.0f, out->particle);
    g_scenes.fetch_add(1, std::memory_order_relaxed);
    g_caps.store(caps, std::memory_order_relaxed);
    g_wispCount.store(out->particleCount, std::memory_order_relaxed);
    return true;
}

}  // namespace tsv::sumigakure
