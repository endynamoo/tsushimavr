#include "game/JutsuGame.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "game/CameraProbe.h"
#include "game/ChiHomuraGame.h"
#include "game/InfiniteResolveGame.h"
#include "game/MushinGame.h"
#include "game/RealHit.h"
#include "game/SmokeAtPoint.h"
#include "game/SmokeAtPointGame.h"
#include "xr/HeadTracking.h"

namespace tsv::jutsu {
namespace {

constexpr const char* kName = "jutsu";

std::atomic<uintptr_t> g_base{0};
std::mutex g_lock;  // g_config, g_book
Config g_config;
Book g_book;

// Kemuri's smoke, asked by a cast (the XR thread) and made on the game's thread (GameStep).
std::atomic<uint64_t> g_kemuriAsk{0};  // when, 0 none
std::atomic<uint8_t> g_kemuriPay{0};    // Pay
std::atomic<float> g_kemuriResolve{0.0f};
constexpr uint64_t kKemuriFreshMs = 1000;
constexpr uintptr_t kPlace = 0x180;  // a person's feet, the world (cm)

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

// What a cast may cost, read now (the XR thread; plain reads of Jin, as the other spells do).
Situation Read(uint64_t now) {
    Situation in;
    in.now = now;
    in.free = infiniteresolve::On();
    const uintptr_t base = g_base.load(std::memory_order_relaxed);
    float resolve = 0.0f;
    in.resolveKnown = !in.free && base && mushin::ReadJinResolve(base, &resolve);
    in.resolve = resolve;
    in.smokeBombs = base ? camera::SmokeBombCount() : -1;
    return in;
}

// The effect itself. False: it could not start (its own switch off).
bool Start(Spell spell, const Decision& d) {
    switch (spell) {
        case Spell::GhostHost:
            realhit::CastGhostHost();  // the camera update starts it (GhostHost.h, ghost_host.txt)
            return true;
        case Spell::ChiHomura:
            return chihomura::CastFromSign();  // the pose job lights it, its own gate decides
        case Spell::Kemuri:
            g_kemuriPay.store(static_cast<uint8_t>(d.pay), std::memory_order_relaxed);
            g_kemuriResolve.store(d.resolve, std::memory_order_relaxed);
            g_kemuriAsk.store(GetTickCount64(), std::memory_order_relaxed);
            return true;
        case Spell::Guide:
            return true;  // the caller opens the VR menu
        case Spell::Hachiman:
            // The camera update plans the chain and pays (RealHit.cpp HachimanStep).
            realhit::CastHachiman(d.pay == Pay::Resolve, d.resolve);
            return true;
        default:
            return false;
    }
}

}  // namespace

void Install(uintptr_t base) { g_base.store(base, std::memory_order_relaxed); }

void SetSettings(bool exists, const std::string& text) {
    const Config c = Parse(exists ? text : std::string());
    {
        std::lock_guard lock(g_lock);
        g_config = c;
    }
    std::string rules;
    for (int i = 0; i < kSpells; ++i) {
        const Rule& r = c.rules[i];
        char one[128];
        std::snprintf(one, sizeof(one), "%s%s %.1f Resolve%s, %.0f s", i ? "; " : "",
                      SpellId(static_cast<Spell>(i)), r.cost,
                      r.smokeFirst ? " (or one smoke bomb first)" : r.selfPays ? " (its own)" : "",
                      r.cooldownS);
        rules += one;
    }
    Log("%s: %s%s: %s", kName, exists ? "jutsu.txt" : "no jutsu.txt (the defaults)",
        c.on ? "" : ", OFF (no costs, no cooldowns here)", rules.c_str());
    if (c.flurryKey) {
        Log("%s: Hachiman's Fury asks the game's flurry %016llX first when Jin's katana has it",
            kName, static_cast<unsigned long long>(c.flurryKey));
    }
    if (c.badLines > 0) {
        Log("%s: %d line(s) of jutsu.txt not understood, the first: \"%s\"", kName, c.badLines,
            c.firstBad.c_str());
    }
}

bool Ask(const std::string& effect) {
    Spell spell = Spell::Count;
    if (!SpellOfId(effect, &spell)) {
        Log("%s: %s is no spell the mod knows: nothing happens (refused)", kName, effect.c_str());
        return false;
    }
    const uint64_t now = GetTickCount64();
    const Situation in = Read(now);
    Decision d;
    {
        std::lock_guard lock(g_lock);
        d = g_book.Decide(spell, g_config, in);
        if (d.refusal == Refusal::None) g_book.Commit(spell, g_config, now);
    }
    char have[96];
    std::snprintf(have, sizeof(have), "Resolve %s%.2f, smoke bombs %d%s",
                  in.resolveKnown ? "" : "not known ", in.resolve, in.smokeBombs,
                  in.free ? ", infinite_resolve.txt" : "");
    if (d.refusal == Refusal::Cooldown) {
        Log("%s: %s REFUSED: %s (%.1f s left; %s)", kName, SpellName(spell), RefusalName(d.refusal),
            d.leftS, have);
        return false;
    }
    if (d.refusal == Refusal::Resolve) {
        Log("%s: %s REFUSED: %s (it needs %.1f; %s)", kName, SpellName(spell), RefusalName(d.refusal),
            d.need, have);
        return false;
    }
    if (!Start(spell, d)) {
        Refund(spell, RefusalName(Refusal::EffectOff));
        return false;
    }
    float cooldown = 0.0f;
    {
        std::lock_guard lock(g_lock);
        cooldown = g_book.LeftS(spell, now);
    }
    Log("%s: %s CAST: the cost %s%s (%s); again in %.0f s", kName, SpellName(spell), PayName(d.pay),
        d.pay == Pay::Resolve ? " (spent when it goes)" : "", have, cooldown);
    return true;
}

uint64_t FlurryKey() {
    std::lock_guard lock(g_lock);
    return g_config.flurryKey;
}

uintptr_t Base() { return g_base.load(std::memory_order_relaxed); }

void Refund(Spell spell, const char* why) {
    {
        std::lock_guard lock(g_lock);
        g_book.Refund(spell);
    }
    Log("%s: %s did not go (%s): its cooldown is cleared", kName, SpellName(spell), why);
}

void GameStep(uintptr_t jin, bool dead, uint64_t now) {
    const uint64_t ask = g_kemuriAsk.exchange(0, std::memory_order_relaxed);
    if (!ask) return;
    const Pay pay = static_cast<Pay>(g_kemuriPay.load(std::memory_order_relaxed));
    const float resolve = g_kemuriResolve.load(std::memory_order_relaxed);
    if (now > ask && now - ask > kKemuriFreshMs) {
        Refund(Spell::Kemuri, "its ask went stale (the camera update did not run)");
        return;
    }
    float feet[3] = {};
    if (!jin || dead || !ReadValue(jin + kPlace, &feet)) {
        Refund(Spell::Kemuri, !jin ? "Jin is not found" : dead ? "Jin is dead" : "Jin's place not read");
        xr::CuePulse(0.2f, 40);
        return;
    }
    bool fused = false;
    if (!smokeatpoint::Ready(&fused) || !fused) {
        Refund(Spell::Kemuri, "the game's smoke bomb code was not found (SmokeAtPoint)");
        xr::CuePulse(0.2f, 40);
        return;
    }
    // The game's own smoke bomb made at his feet and set off at once (Kage-Kubi's way).
    if (!smokeatpoint::Spawn(smokeatpoint::kAmmoSmoke, feet, smokeatpoint::kLiftDefault, 0.0f,
                             "kemuri at Jin's feet")) {
        Refund(Spell::Kemuri, "the game made no smoke bomb");
        xr::CuePulse(0.2f, 40);
        return;
    }
    char paid[128] = "";
    if (pay == Pay::SmokeBomb) {
        int left = -1;
        const int had = camera::SmokeBombCount();
        const bool spent = camera::SpendSmokeBomb(&left);
        std::snprintf(paid, sizeof(paid), "one smoke bomb: %d -> %d%s", had, left,
                      spent ? "" : " (the spend FAILED: free)");
    } else if (pay == Pay::Resolve) {
        const uintptr_t base = g_base.load(std::memory_order_relaxed);
        float before = 0.0f;
        const bool known = base && mushin::ReadJinResolve(base, &before);
        const bool spent = base && mushin::SpendJinResolve(base, resolve);
        std::snprintf(paid, sizeof(paid), "no smoke bomb: %.1f Resolve%s (%.2f before)", resolve,
                      spent ? " spent" : " NOT spent (the spend failed)", known ? before : -1.0f);
    } else {
        std::snprintf(paid, sizeof(paid), "%s", PayName(pay));
    }
    xr::CuePulse(0.45f, 350);  // a low long pulse on both hands
    Log("%s: KEMURI: the game's smoke bomb set off at Jin's feet (%.0f, %.0f, %.0f) %.2f s after "
        "the sign; the cost: %s",
        kName, feet[0], feet[1], feet[2], (now > ask ? now - ask : 0) / 1000.0, paid);
}

}  // namespace tsv::jutsu
