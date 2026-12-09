#include "game/JutsuGame.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "game/CameraProbe.h"
#include "game/InfiniteResolveGame.h"
#include "game/MushinGame.h"
#include "game/RealHit.h"

namespace tsv::jutsu {
namespace {

constexpr const char* kName = "jutsu";

std::atomic<uintptr_t> g_base{0};
std::mutex g_lock;  // g_config, g_book
Config g_config;
Book g_book;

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
    (void)d;
    switch (spell) {
        case Spell::GhostHost:
            realhit::CastGhostHost();  // the camera update starts it (GhostHost.h, ghost_host.txt)
            return true;
        case Spell::Guide:
            return true;  // the caller opens the VR menu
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

void Refund(Spell spell, const char* why) {
    {
        std::lock_guard lock(g_lock);
        g_book.Refund(spell);
    }
    Log("%s: %s did not go (%s): its cooldown is cleared", kName, SpellName(spell), why);
}

void GameStep(uintptr_t jin, bool dead, uint64_t now) {
    (void)jin;
    (void)dead;
    (void)now;
}

}  // namespace tsv::jutsu
